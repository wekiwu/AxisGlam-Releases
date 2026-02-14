#include <iostream>
#include <cmath>
#include <string>

// Forward declaration for friend function
class Gear;

// Represents a Pinion (external gear meshing with an internal gear)
class Pinion {
public:
    std::string name;
    int teeth;          // Number of teeth (N1)
    double module;      // Module (m)
    double pressureAngle; // Pressure angle (alpha) in degrees

    // Constructor
    Pinion(std::string n, int t, double m, double pa)
        : name(n), teeth(t), module(m), pressureAngle(pa) {}

    // Calculates Pitch Diameter of the pinion
    double getPitchDiameter() const {
        return teeth * module;
    }

    // Calculates Addendum (standard)
    double getAddendum() const {
        return module; // For standard gears
    }

    // Calculates Dedendum (standard)
    double getDedendum() const {
        return 1.25 * module; // For standard gears
    }

    // Calculates Base Diameter
    double getBaseDiameter() const {
        return getPitchDiameter() * cos(pressureAngle * M_PI / 180.0);
    }

    // Prints basic info
    void printInfo() const {
        std::cout << "--- Pinion: " << name << " ---" << std::endl;
        std::cout << "Teeth (N1): " << teeth << ", Module (m): " << module << ", Pressure Angle (deg): " << pressureAngle << std::endl;
        std::cout << "Pitch Dia: " << getPitchDiameter() << ", Addendum: " << getAddendum() << ", Dedendum: " << getDedendum() << std::endl;
        std::cout << "-------------------------" << std::endl;
    }
};

// Represents an Internal Gear
class InternalGear {
public:
    std::string name;
    int teeth;          // Number of teeth (N2)
    double module;      // Module (m) - Same as pinion for meshing
    double pressureAngle; // Pressure angle (alpha) - Same as pinion

    // Constructor
    InternalGear(std::string n, int t, double m, double pa)
        : name(n), teeth(t), module(m), pressureAngle(pa) {}

    // Calculates Pitch Diameter of the internal gear
    double getPitchDiameter() const {
        return teeth * module;
    }

    // Calculates Addendum (for internal gear)
    double getAddendum() const {
        return module; // Standard addendum
    }

    // Calculates Dedendum (for internal gear)
    double getDedendum() const {
        return 1.25 * module; // Standard dedendum
    }

    // Calculates Base Diameter
    double getBaseDiameter() const {
        return getPitchDiameter() * cos(pressureAngle * M_PI / 180.0);
    }

    // Calculates Center Distance (C = R2 - R1 = (N2-N1)*m/2)
    double getCenterDistance(const Pinion& p) const {
        return (teeth - p.teeth) * module / 2.0; // {Link: NASA (.gov) https://ntrs.nasa.org/api/citations/19830011874/downloads/19830011874.pdf}
    }

    void printInfo()
