#!/usr/bin/env python3
"""Generate a showcase .axisglam file with both 2D layers and 3D objects."""
import json, math, sys, os

def make_box_mesh(w, d, h):
    """Create a box mesh centered at origin with dimensions w x d x h."""
    hw, hd, hh = w/2, d/2, h/2
    verts = [
        [-hw,-hd,-hh],[hw,-hd,-hh],[hw,hd,-hh],[-hw,hd,-hh],
        [-hw,-hd, hh],[hw,-hd, hh],[hw,hd, hh],[-hw,hd, hh]
    ]
    indices = [
        0,1,2, 0,2,3,  # bottom
        4,6,5, 4,7,6,  # top
        0,5,1, 0,4,5,  # front
        2,7,3, 2,6,7,  # back
        1,6,2, 1,5,6,  # right
        3,4,0, 3,7,4   # left
    ]
    return [verts, indices]

def make_cylinder_mesh(height, radius, segments=16):
    """Create a cylinder mesh centered at origin."""
    verts = []
    indices = []
    hh = height / 2
    # Bottom center (0), top center (1)
    verts.append([0, 0, -hh])  # 0: bottom center
    verts.append([0, 0, hh])   # 1: top center
    # Bottom ring: indices 2..2+segments-1
    # Top ring: indices 2+segments..2+2*segments-1
    for i in range(segments):
        angle = 2 * math.pi * i / segments
        x = radius * math.cos(angle)
        y = radius * math.sin(angle)
        verts.append([round(x,4), round(y,4), -hh])
    for i in range(segments):
        angle = 2 * math.pi * i / segments
        x = radius * math.cos(angle)
        y = radius * math.sin(angle)
        verts.append([round(x,4), round(y,4), hh])
    
    bot_start = 2
    top_start = 2 + segments
    for i in range(segments):
        j = (i + 1) % segments
        # Bottom fan
        indices.extend([0, bot_start + j, bot_start + i])
        # Top fan
        indices.extend([1, top_start + i, top_start + j])
        # Side quads (2 triangles each)
        indices.extend([bot_start + i, bot_start + j, top_start + j])
        indices.extend([bot_start + i, top_start + j, top_start + i])
    return [verts, indices]

def make_sphere_mesh(radius, segments=12):
    """Create a UV sphere mesh centered at origin."""
    verts = []
    indices = []
    rings = segments // 2
    # Top pole
    verts.append([0, 0, radius])  # 0
    # Rings
    for i in range(1, rings):
        phi = math.pi * i / rings
        z = radius * math.cos(phi)
        r = radius * math.sin(phi)
        for j in range(segments):
            theta = 2 * math.pi * j / segments
            x = r * math.cos(theta)
            y = r * math.sin(theta)
            verts.append([round(x,4), round(y,4), round(z,4)])
    # Bottom pole
    bot_pole = len(verts)
    verts.append([0, 0, -radius])
    
    # Top cap
    for j in range(segments):
        j_next = (j + 1) % segments
        indices.extend([0, 1 + j, 1 + j_next])
    # Middle rings
    for i in range(rings - 2):
        ring_start = 1 + i * segments
        next_ring = ring_start + segments
        for j in range(segments):
            j_next = (j + 1) % segments
            indices.extend([ring_start + j, next_ring + j, next_ring + j_next])
            indices.extend([ring_start + j, next_ring + j_next, ring_start + j_next])
    # Bottom cap
    last_ring = 1 + (rings - 2) * segments
    for j in range(segments):
        j_next = (j + 1) % segments
        indices.extend([bot_pole, last_ring + j_next, last_ring + j])
    return [verts, indices]

def make_cone_mesh(height, radius, top_radius=0, segments=16):
    """Create a cone mesh centered at origin."""
    verts = []
    indices = []
    hh = height / 2
    if top_radius <= 0.001:
        # Simple cone with apex
        verts.append([0, 0, hh])    # 0: apex
        verts.append([0, 0, -hh])   # 1: bottom center
        # Bottom ring: indices 2..2+segments-1
        for i in range(segments):
            angle = 2 * math.pi * i / segments
            x = radius * math.cos(angle)
            y = radius * math.sin(angle)
            verts.append([round(x,4), round(y,4), -hh])
        bot_start = 2
        for i in range(segments):
            j = (i + 1) % segments
            # Side
            indices.extend([0, bot_start + i, bot_start + j])
            # Bottom
            indices.extend([1, bot_start + j, bot_start + i])
    else:
        # Truncated cone
        verts.append([0, 0, -hh])  # 0: bottom center
        verts.append([0, 0, hh])   # 1: top center
        for i in range(segments):
            angle = 2 * math.pi * i / segments
            verts.append([round(radius*math.cos(angle),4), round(radius*math.sin(angle),4), -hh])
        for i in range(segments):
            angle = 2 * math.pi * i / segments
            verts.append([round(top_radius*math.cos(angle),4), round(top_radius*math.sin(angle),4), hh])
        bot_start = 2
        top_start = 2 + segments
        for i in range(segments):
            j = (i + 1) % segments
            indices.extend([0, bot_start + j, bot_start + i])
            indices.extend([1, top_start + i, top_start + j])
            indices.extend([bot_start + i, bot_start + j, top_start + j])
            indices.extend([bot_start + i, top_start + j, top_start + i])
    return [verts, indices]

def main():
    # Read existing 2D showcase file
    src = r"d:\Share\AxisGlam\showcase_hero.laserapp"
    if not os.path.exists(src):
        print(f"Source file not found: {src}")
        sys.exit(1)
    
    with open(src, 'r', encoding='utf-8') as f:
        project = json.load(f)
    
    # Update format
    project["format"] = "axisglam-project"
    
    # Create 3D scene with multiple primitives
    objects = [
        {
            "objectId": 1,
            "name": "Box 1",
            "type": "box",
            "color": "#b4b4dc",
            "visible": True,
            "locked": False,
            "position": {"x": 0, "y": 0, "z": 0},
            "rotation": {"x": 0, "y": 0, "z": 0},
            "scale": {"x": 1, "y": 1, "z": 1},
            "paramA": 20, "paramB": 20, "paramC": 20,
            "segments": 32,
            "stressPreset": 1,
            "infillPercent": 20,
            "infillPattern": 0,
            "mesh": make_box_mesh(20, 20, 20)
        },
        {
            "objectId": 2,
            "name": "Cylinder 1",
            "type": "cylinder",
            "color": "#5dade2",
            "visible": True,
            "locked": False,
            "position": {"x": 35, "y": 0, "z": 0},
            "rotation": {"x": 0, "y": 0, "z": 0},
            "scale": {"x": 1, "y": 1, "z": 1},
            "paramA": 25, "paramB": 10, "paramC": 0,
            "segments": 16,
            "stressPreset": 1,
            "infillPercent": 20,
            "infillPattern": 0,
            "mesh": make_cylinder_mesh(25, 10, 16)
        },
        {
            "objectId": 3,
            "name": "Sphere 1",
            "type": "sphere",
            "color": "#e74c3c",
            "visible": True,
            "locked": False,
            "position": {"x": -35, "y": 0, "z": 0},
            "rotation": {"x": 0, "y": 0, "z": 0},
            "scale": {"x": 1, "y": 1, "z": 1},
            "paramA": 12, "paramB": 12, "paramC": 12,
            "segments": 12,
            "stressPreset": 1,
            "infillPercent": 20,
            "infillPattern": 0,
            "mesh": make_sphere_mesh(12, 12)
        },
        {
            "objectId": 4,
            "name": "Cone 1",
            "type": "cone",
            "color": "#2ecc71",
            "visible": True,
            "locked": False,
            "position": {"x": 0, "y": 35, "z": 0},
            "rotation": {"x": 0, "y": 0, "z": 0},
            "scale": {"x": 1, "y": 1, "z": 1},
            "paramA": 20, "paramB": 10, "paramC": 0,
            "segments": 16,
            "stressPreset": 1,
            "infillPercent": 20,
            "infillPattern": 0,
            "mesh": make_cone_mesh(20, 10, 0, 16)
        },
        {
            "objectId": 5,
            "name": "Platform",
            "type": "box",
            "color": "#f39c12",
            "visible": True,
            "locked": False,
            "position": {"x": 0, "y": -25, "z": 0},
            "rotation": {"x": 0, "y": 0, "z": 0},
            "scale": {"x": 1, "y": 1, "z": 1},
            "paramA": 80, "paramB": 10, "paramC": 5,
            "segments": 32,
            "stressPreset": 1,
            "infillPercent": 20,
            "infillPattern": 0,
            "mesh": make_box_mesh(80, 10, 5)
        }
    ]
    
    features = []
    for obj in objects:
        features.append({
            "featureId": obj["objectId"],
            "kind": "create",
            "label": f"Create {obj['name']}",
            "objectId": obj["objectId"],
            "dependsOnFeatureIds": [],
            "suppressed": False,
            "detailJson": ""
        })
    
    scene3d = {
        "version": 5,
        "buildPlate": {"x": 300, "y": 200, "z": 0},
        "cameraDistance": 150,
        "cameraYaw": 35,
        "cameraPitch": 25,
        "cameraTarget": {"x": 0, "y": 0, "z": 10},
        "objects": objects,
        "features": features,
        "selected": [0],
        "sketches": {},
        "selectedSketchEntityId": -1
    }
    
    # Embed scene3d as a JSON string (matching how the app serializes it)
    project["scene3d"] = json.dumps(scene3d, separators=(',', ':'))
    
    # Write output
    dst = r"d:\Share\AxisGlam\showcase_hero.axisglam"
    with open(dst, 'w', encoding='utf-8') as f:
        json.dump(project, f, separators=(',', ':'))
    
    # Count stats
    total_verts = sum(len(o["mesh"][0]) for o in objects)
    total_tris = sum(len(o["mesh"][1])//3 for o in objects)
    print(f"Created {dst}")
    print(f"  2D layers: {len(project['document']['layers'])}")
    print(f"  3D objects: {len(objects)}")
    print(f"  Total vertices: {total_verts}, triangles: {total_tris}")
    print(f"  File size: {os.path.getsize(dst):,} bytes")

if __name__ == "__main__":
    main()
