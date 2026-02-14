# GearGenerator Features - Quick Start Guide

## What's New in LaserApp

You now have access to professional-grade gear design tools inspired by GearGenerator and used in industrial design:

### 1. **Gear Animation Viewer** ✨
See your gears mesh together in real-time, just like on geargenerator.com

### 2. **Helical Gear Support** 
Create smooth, quiet helical gears for high-speed applications

### 3. **Bevel Gears**
Design gears that mesh at 90° angles

### 4. **Worm Gears**
Achieve extreme gear ratios (100:1) in compact spaces

### 5. **Intelligent Gear Train Solver**
Automatically find the best multi-stage gear combinations

---

## Getting Started

### For External Gear Pairs

**Old Way (still works):**
1. Create → Generate → Gear Pair
2. Set teeth and module
3. Export SVG

**New Way (with animation):**
1. Create → Generate → Gear Pair
2. Set teeth and module
3. **New:** Click "Show Animation" or "Generate → Show Gear Animator"
4. Watch gears mesh in real-time
5. Adjust parameters to see changes instantly
6. Export when satisfied

### For Internal Gears

**Enhanced Internal Gear Animator:**
1. Create → Generate → Internal Gear + Pinion
2. Check "Show Animation" (new checkbox)
3. See the internal ring and pinion meshing
4. Visualize contact points
5. Export knowing meshing is perfect

### For Helical Gears (NEW!)

**Create smooth, high-speed gears:**
1. Create → Generate → **Helical Gear Pair** ← NEW!
2. Set:
   - Teeth (pinion & gear)
   - **Module** (2.0 mm is common)
   - **Helix Angle** (15-30° for smooth meshing, 0° = spur)
   - **Face Width** (how wide the teeth are)
3. View:
   - Contact Ratio (2.0-3.0 is excellent, 1.5+ is acceptable)
   - Mesh Efficiency (96-98% is excellent)
4. Export

**Why Helical?**
- ✓ Quieter operation
- ✓ Smoother meshing (multiple teeth in contact)
- ✓ Higher load capacity
- ✓ Better efficiency
- ✗ More complex to cut on laser (shows twisted profile)

### For Bevel Gears (NEW!)

**Design gears that mesh at 90°:**
1. Create → Generate → **Bevel Gears** ← NEW!
2. Set teeth and module for each gear
3. **Cone Angle** (45° for equal speed, <45° for speed reduction)
4. Export conical profiles for laser cutting

### For Worm Gears (NEW!)

**Create extreme reduction ratios:**
1. Create → Generate → **Worm & Worm Gear** ← NEW!
2. Worm: Set leads (threads), spiral angle
3. Worm Gear: Set teeth (typically 40-100)
4. Results in 30:1, 50:1, even 100:1+ ratios
5. Export for laser cutting individual gears

### For Multi-Stage Reduction (NEW!)

**Automatically solve complex gear trains:**
1. Create → Generate → **Gear Train Solver** ← NEW!
2. Enter desired ratio (e.g., 10:1)
3. Set constraints:
   - Minimum teeth (12 is standard)
   - Maximum teeth (100 is typical)
   - Number of stages (2-3 recommended)
4. Get top 10 solutions ranked by accuracy
5. Select best option and generate

Example: Want 10:1 reduction?
- System finds: [20→30] × [20→30] = 10:1 (perfect!)
- Or: [15→40] × [20→30] = 10.67:1 (6.7% error, acceptable)
- Pick the one that fits your space

---

## Gear Animation Controls

### In the Animator Window

| Control | Action |
|---------|--------|
| **▶ Play** | Start animation |
| **⏸ Pause** | Stop animation |
| **Speed slider** | Change RPM (10-1000) |
| **Scroll wheel** | Zoom in/out |
| **Middle-click + drag** | Pan around |

### Visualization Options

| Option | Shows | Use When |
|--------|-------|----------|
| **Pitch Circles** | Reference circles (design basis) | Always useful |
| **Base Circles** | Involute foundation | For technical analysis |
| **Involutes** | True tooth profiles | Understanding tooth shape |
| **Contact Points** | Where teeth actually touch | Verify no interference |

---

## Parameter Explanation

### Basic Gear Parameters

**Teeth (Z)**
- Number of teeth on the gear
- Larger = larger gear, slower speed
- Minimum recommended: 12 teeth
- Ratio = Teeth₂ ÷ Teeth₁

**Module (M)**
- Tooth size in mm (European standard)
- Or use DP (Diametral Pitch) in inches
- Common values: 0.5, 1.0, 1.5, 2.0, 2.5, 3.0
- Pitch Diameter = Module × Teeth

**Pressure Angle (PA)**
- Standard: **20°** (most common, best for general use)
- 14.5° (old industrial standard, smoother)
- 25° (higher load capacity, more stress)

**Backlash**
- Clearance between meshing teeth
- Prevents binding if gears have manufacturing error
- Typical: 0.1-0.3 mm
- 0 = no clearance (perfect factory conditions)

### Helical/Bevel Specific

**Helix Angle**
- 0° = Spur gear (simple, loud, vibration)
- 15-30° = Helical (smooth, quiet, efficient)
- 45° = Extreme (rarely used, complex)

**Face Width**
- How wide the gear teeth extend
- Larger = stronger, but more inertia
- Typical: 5-20 mm for laser-cut gears

**Cone Angle** (Bevel only)
- 45° = Both gears same speed (input RPM = output RPM)
- <45° = Pinion in, Ring out (speed reduction)
- >45° = Ring in, Pinion out (speed increase)

---

## Visual Indicators in Animation

### Green Dots (Contact Points)
- Show where teeth are actually touching
- Should form a smooth line of action
- If scattered: something wrong with design

### Yellow Circles (Tooth Outlines)
- Actual involute profiles
- One tooth profile shown, repeated around gear
- Should not overlap (no interference)

### Dashed Gray Circles (Pitch Circles)
- Reference design diameter
- Teeth roughly centered on pitch circle
- Center-to-center distance = sum of pitch radii

### Blue Circles (Base Circles)
- Mathematical basis of involute curve
- Should not be larger than root circle
- Advanced technical visualization

---

## Design Tips & Best Practices

### For Smooth Operation
✓ Use helical gears instead of spur (20-30° helix angle)
✓ Aim for contact ratio ≥ 2.0
✓ Keep pressure angle at 20° unless specific need
✓ Use small backlash (0.1 mm) if precise, more (0.3mm) if messy

### For Durability
✓ Larger module = stronger teeth (but slower speed)
✓ Wider face width = higher load capacity
✓ Minimum 12 teeth (more is better for smooth operation)
✓ Bevel gears: use 45° for equal load distribution

### For Laser Cutting
✓ Module ≥ 1.0 mm (laser can't cut tiny teeth reliably)
✓ Account for kerf width (typically 0.1-0.2 mm)
✓ Check "Show Animation" to verify no overlapping teeth
✓ Export as SVG, adjust kerf compensation in settings

### For Assembly
✓ Bore diameter: match your shaft
✓ Add keyway for positive drive (square key)
✓ Use D-flat bore for security
✓ Consider lightening holes to reduce inertia

---

## Common Gear Ratios & Examples

### Speed Reducers (slower output)
| Ratio | Example Configuration | Use Case |
|-------|-----|----------|
| 2:1 | 20 teeth → 40 teeth | Gentle reduction |
| 3:1 | 20 teeth → 60 teeth | Motors to machinery |
| 5:1 | 20 teeth → 100 teeth | Significant reduction |
| 10:1 | [20→30] × [20→30] | Heavy reduction, 2-stage |
| 30:1 | [20→60] × [20→30] | Extreme reduction |

### For Laser Cutters
- XY motion: Often 4:1 or 5:1 (convert motor speed to reasonable belt/pulley speed)
- Rotary attachment: Usually 1:1 to 3:1 (maintain resolution)

### For Robotics
- Joint motors: 50:1 to 100:1 (motor speed down to robot speed)
- Multi-stage often better than single large gear

---

## Troubleshooting

### Animation Looks Wrong

**Gears overlap or interfere:**
- Check module/teeth combination
- Reduce backlash (set to 0)
- Verify pressure angle is 20°

**Contact points don't form a line:**
- Increase pressure angle
- Check gear tooth count difference
- Reduce backlash

**Animation is choppy:**
- Close other applications
- Reduce animation speed (lower RPM)
- Zoom out to show less detail

### Gear Cutting Issues

**Teeth don't cut crisply:**
- Module too small for your laser
- Try ≥ 1.5 mm module
- Increase power/reduce speed

**Gears don't mesh well after cutting:**
- Add more backlash (0.2-0.3 mm)
- Material might be warping (use different material)
- Adjust pressure angle to 14.5° for smoother

### Solver Can't Find Solution

**For 10:1 reduction, no solutions found:**
- Increase max teeth from 100 to 120-150
- Try 3 stages instead of 2
- Accept 10.5:1 instead of exact 10:1

---

## Exporting Your Gears

1. **After designing in Animator:**
   - Click OK to insert gears into document
   - Gears appear as new shapes
   - Select and arrange as needed

2. **Before cutting:**
   - View → Show Kerf Preview (if enabled)
   - Adjust kerf compensation in settings
   - Test on scrap material first

3. **Export:**
   - File → Export G-code (for laser)
   - Or File → Save As SVG (for other tools)

---

## Advanced Usage

### Custom Helix Angles

| Angle | Behavior | Use |
|-------|----------|-----|
| 0° | Spur gear (loud) | Simple, traditional |
| 5-10° | Light helix (quieter) | Low-speed, easy cutting |
| 15-20° | Standard helical | Balanced smooth/cutting |
| 25-30° | Aggressive helical | High-speed, smooth |
| 35-45° | Very steep | Racing/precision (hard to cut) |

### Multi-Stage Gear Trains

**Manual Design:**
1. Generate stage 1: 20 teeth → 40 teeth (2:1)
2. Generate stage 2: 20 teeth → 40 teeth (2:1)
3. Total: 4:1 ratio, more gradual stress

**Automatic (Solver):**
1. Generate → Gear Train Solver
2. Enter 4:1
3. Select best solution from suggestions
4. Export all gears

**Advantages of Multi-Stage:**
- Spreads load evenly
- Smaller individual gears (easier to cut)
- Better efficiency
- More compact arrangement options

---

## Performance & Cutting Times

For typical laser (40W CO₂):

| Gear Size | Module | Cutting Time | Notes |
|-----------|--------|--------------|-------|
| 40mm diameter | 1.0 | 2-3 min | Very fast |
| 80mm diameter | 2.0 | 5-8 min | Medium gear |
| 150mm diameter | 2.0 | 15-20 min | Large gear, check power |
| Multiple gears | Varies | 30-60 min | Optimize nesting |

*Times are approximate; actual depends on material and laser power*

---

## Learning Resources

- **YouTube:** Search "involute gear animation" to understand tooth profiles
- **Wikipedia:** "Involute" for mathematical background
- **GearGenerator:** Online tool showing what we've recreated
- **ANSI/AGMA Standards:** For professional specifications

---

## Tips for Success

1. **Start Simple:** Generate basic 2:1 or 3:1 reduction first
2. **Test Animation:** Always check animation before cutting
3. **Use Visualization:** Enable contact points, pitch circles
4. **Add Backlash:** 0.1-0.2 mm helps real gears mesh better
5. **Document Design:** Save SVG with parameters noted
6. **Test Cut:** Always test on scrap material
7. **Observe Meshing:** Run gears briefly to verify smooth motion
8. **Plan Assembly:** Consider bore size, keyways, bearings early

---

## Next Steps

1. Try the **Gear Animator** with default values
2. Play with speed slider - see how ratio affects rotation
3. Generate a **Helical Gear Pair** to see smooth meshing
4. Use **Gear Train Solver** to find a 5:1 reduction
5. Export and cut - test on cardboard first!

Happy gear designing! 🎯⚙️

