// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "helical_gears.h"
#define _USE_MATH_DEFINES
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <algorithm>

namespace helical_gears {

QVector<QPointF> generateHelicalGearProfile(const HelicalGearParams &params, 
											int pointsPerTooth) {
	QVector<QPointF> profile;

	// Basic gear dimensions
	double dp = params.moduleMm * params.teeth;
	double rp = dp / 2.0;
	double db = dp * std::cos(params.pressureAngleDeg * M_PI / 180.0);
	double rb = db / 2.0;
	double ra = rp + params.moduleMm;
	double rf = rp - 1.25 * params.moduleMm;

	// Helical angle in radians
	double psi = params.helixAngleDeg * M_PI / 180.0;

	// Generate involute profile with helical twist
	double baseAngle = M_PI / params.teeth;
	
	for (int i = 0; i < pointsPerTooth; ++i) {
		double t = double(i) / (pointsPerTooth - 1);
		double angle = t * baseAngle;

		// Standard involute
		double x = rb * (std::cos(angle) + angle * std::sin(angle));
		double y = rb * (std::sin(angle) - angle * std::cos(angle));

		// Apply helical twist: rotate based on y position (helix advancement)
		// The helix causes the tooth to rotate as you move along the face width
		double face_fraction = 0.5;  // Center of face for profile display
		double helical_twist = psi * face_fraction;
		double ca = std::cos(helical_twist);
		double sa = std::sin(helical_twist);

		double x_rotated = x * ca - y * sa;
		double y_rotated = x * sa + y * ca;

		profile.push_back(QPointF(x_rotated, y_rotated));
	}

	return profile;
}

QVector<QPointF> generateBevelGearProfile(const BevelGearParams &params,
										  int pointsPerTooth) {
	QVector<QPointF> profile;

	// Bevel gear dimensions - scaled by cone angle
	double dp = params.moduleMm * params.teeth;
	double rp = dp / 2.0;
	double cone = params.coneAngleDeg * M_PI / 180.0;

	// Cone face radius (at mid-face)
	double rf_cone = rp / std::sin(cone);
	if (std::abs(std::sin(cone)) < 1e-6) rf_cone = rp;

	double db = dp * std::cos(params.pressureAngleDeg * M_PI / 180.0);
	double rb = db / 2.0;

	// Generate profile along the cone surface
	double baseAngle = M_PI / params.teeth;

	for (int i = 0; i < pointsPerTooth; ++i) {
		double t = double(i) / (pointsPerTooth - 1);
		double angle = t * baseAngle;

		// Involute at cone surface
		double radius = rb / std::sin(cone);
		if (std::abs(std::sin(cone)) < 1e-6) radius = rb;

		double x = radius * (std::cos(angle) + angle * std::sin(angle));
		double y = radius * (std::sin(angle) - angle * std::cos(angle));

		// Project back to pitch cone
		double projected_x = x * std::sin(cone);
		double projected_y = y;

		profile.push_back(QPointF(projected_x, projected_y));
	}

	return profile;
}

QVector<QPointF> generateWormProfile(const WormParams &params,
									  int pointsPerLead) {
	QVector<QPointF> profile;

	double pitchMm = params.moduleMm * M_PI;
	double lead = pitchMm * params.teeth;

	// Generate one thread of the worm
	for (int i = 0; i < pointsPerLead; ++i) {
		double t = double(i) / (pointsPerLead - 1);
		double axialDist = t * lead;

		// Worm profile is roughly circular at the axis
		// x = radius, z = axial position, theta = rotation
		double angle = 2.0 * M_PI * t * params.handedness;
		double radius = params.pitchDiameterMm / 2.0;

		double x = radius * std::cos(angle);
		double y = radius * std::sin(angle);

		// Axial position encoded in the parametric form
		profile.push_back(QPointF(x, y));
	}

	return profile;
}

QVector<QPointF> generateWormGearProfile(const WormGearParams &params,
										 int pointsPerTooth) {
	QVector<QPointF> profile;

	// Worm gear is similar to helical gear with extreme helix angle
	double dp = params.moduleMm * params.teeth;
	double rp = dp / 2.0;
	double db = dp * std::cos(20.0 * M_PI / 180.0);
	double rb = db / 2.0;

	double baseAngle = M_PI / params.teeth;

	for (int i = 0; i < pointsPerTooth; ++i) {
		double t = double(i) / (pointsPerTooth - 1);
		double angle = t * baseAngle;

		double x = rb * (std::cos(angle) + angle * std::sin(angle));
		double y = rb * (std::sin(angle) - angle * std::cos(angle));

		profile.push_back(QPointF(x, y));
	}

	return profile;
}

QVector<GearTrainSolution> solveGearTrain(double targetRatio,
										  int minTeeth,
										  int maxTeeth,
										  int maxStages) {
	QVector<GearTrainSolution> solutions;

	if (maxStages >= 1) {
		// Single stage: G2/G1 = target
		for (int z1 = minTeeth; z1 <= maxTeeth; ++z1) {
			double z2_exact = targetRatio * z1;
			int z2 = int(z2_exact + 0.5);
			
			if (z2 >= minTeeth && z2 <= maxTeeth) {
				GearTrainSolution sol;
				sol.gear1Teeth = z1;
				sol.gear2Teeth = z2;
				sol.actualRatio = double(z2) / double(z1);
				sol.error = std::abs(sol.actualRatio - targetRatio);
				
				if (sol.error < 0.001) {  // Less than 0.1% error
					solutions.push_back(sol);
				}
			}
		}
	}

	if (maxStages >= 2) {
		// Two stage: (G2/G1) * (G4/G3) = target
		for (int z1 = minTeeth; z1 <= maxTeeth; ++z1) {
			for (int z2 = minTeeth; z2 <= maxTeeth; ++z2) {
				double stage1_ratio = double(z2) / double(z1);
				double needed_stage2 = targetRatio / stage1_ratio;

				for (int z3 = minTeeth; z3 <= maxTeeth; ++z3) {
					double z4_exact = needed_stage2 * z3;
					int z4 = int(z4_exact + 0.5);

					if (z4 >= minTeeth && z4 <= maxTeeth) {
						GearTrainSolution sol;
						sol.gear1Teeth = z1;
						sol.gear2Teeth = z2;
						sol.gear3Teeth = z3;
						sol.gear4Teeth = z4;
						sol.actualRatio = (double(z2) / double(z1)) * (double(z4) / double(z3));
						sol.error = std::abs(sol.actualRatio - targetRatio);

						if (sol.error < 0.001) {
							solutions.push_back(sol);
						}
					}
				}
			}
		}
	}

	// Sort by error (best solutions first)
	std::sort(solutions.begin(), solutions.end(),
			  [](const GearTrainSolution &a, const GearTrainSolution &b) {
				  return a.error < b.error;
			  });

	// Remove duplicates and keep only top solutions
	if (solutions.size() > 10) {
		solutions.resize(10);
	}

	return solutions;
}

ContactAnalysis analyzeHelicalGearMesh(const HelicalGearParams &pinion,
									   const HelicalGearParams &gear,
									   double centerDistanceMm) {
	ContactAnalysis analysis;

	// Calculate contact ratio (includes overlap from helix angle)
	double dpP = pinion.moduleMm * pinion.teeth;
	double dpG = gear.moduleMm * gear.teeth;
	double rpP = dpP / 2.0;
	double rpG = dpG / 2.0;

	// Transverse contact ratio
	double dbP = dpP * std::cos(pinion.pressureAngleDeg * M_PI / 180.0);
	double rbP = dbP / 2.0;
	double dbG = dpG * std::cos(gear.pressureAngleDeg * M_PI / 180.0);
	double rbG = dbG / 2.0;

	double raP = rpP + pinion.moduleMm;
	double raG = rpG + gear.moduleMm;

	// Path of contact length
	double ZP = std::sqrt(raP * raP - rbP * rbP);
	double ZG = std::sqrt(raG * raG - rbG * rbG);
	double Zb = centerDistanceMm * std::sin(pinion.pressureAngleDeg * M_PI / 180.0) - rbP - rbG;

	double transverse_contact = (ZP + ZG - Zb) / (M_PI * pinion.moduleMm);

	// Axial overlap ratio (from helix angle)
	double psir = pinion.helixAngleDeg * M_PI / 180.0;
	double psig = gear.helixAngleDeg * M_PI / 180.0;
	double psi_total = psir + psig;

	double overlap = (pinion.faceWidthMm * std::tan(psi_total)) / (M_PI * pinion.moduleMm);

	analysis.contactRatio = transverse_contact;
	analysis.overlapRatio = std::min(overlap, 1.0);  // Cap at 1.0

	// Sliding velocity (approximate)
	double omega_p = 100.0;  // rpm (reference)
	double vp = rpP * omega_p * M_PI / 30.0;  // m/min
	double vg = rpG * omega_p * (double(pinion.teeth) / double(gear.teeth)) * M_PI / 30.0;

	// Sliding at tip
	double alpha_t = std::asin(rbP / raP);
	double slip_velocity = vp / std::cos(alpha_t);
	analysis.slidingVelocity = slip_velocity;

	return analysis;
}

double calculateMeshEfficiency(const HelicalGearParams &pinion,
							   const HelicalGearParams &gear,
							   double centerDistanceMm,
							   double lubricationCoefficient) {
	// Efficiency = 1 - losses
	// Losses include:
	//   - Sliding friction (contact)
	//   - Churning losses
	//   - Bearing losses

	auto contact = analyzeHelicalGearMesh(pinion, gear, centerDistanceMm);

	// Friction coefficient depends on lubrication and contact pressure
	double mu = lubricationCoefficient;

	// Approximate efficiency from contact ratio and friction
	// Higher contact ratio = lower sliding = higher efficiency
	double contact_efficiency = 1.0 - (mu * 0.1 / (contact.contactRatio + contact.overlapRatio));

	// Helix angle increases efficiency by reducing sliding
	double helix_bonus = 1.0 + (pinion.helixAngleDeg / 45.0) * 0.05;  // Up to 5% bonus

	double efficiency = contact_efficiency * helix_bonus * 0.96;  // ~96% base for good gears
	return std::clamp(efficiency, 0.7, 0.99);
}

}  // namespace helical_gears
