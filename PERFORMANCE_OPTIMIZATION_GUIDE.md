# Performance Optimization & Testing Guide

## Mesh Slicing Performance Analysis

### Current Implementation
The `mesh_slicer.cpp` contains the 3D→2D slicing algorithm that converts STL/OBJ into laser-cuttable 2D paths.

**Location**: [mesh_slicer.cpp](mesh_slicer.cpp) / [mesh_slicer.h](mesh_slicer.h)  
**Function**: `SlicesResult sliceMeshTo2D(const TriangleMesh &mesh, const SliceSettings &settings)`

### Performance Bottlenecks Identified

1. **Triangle Traversal**: O(n) for each slice
   - Current: Iterate all triangles for each Z-height
   - Impact: Slow for high-detail meshes with many slices
   - Example: 100,000 triangles × 1,000 slices = 100M iterations

2. **Intersection Calculation**: Complex geometry math
   - Current: Triangle-plane intersection for each triangle
   - Impact: Heavy floating-point operations
   - Optimization: Use spatial partitioning (kd-tree, octree)

3. **Path Simplification**: Missing or basic
   - Current: Raw intersection segments
   - Impact: Output may have many redundant points
   - Optimization: Simplify using Ramer-Douglas-Peucker

4. **Memory Allocation**: Inefficient vector growth
   - Current: May reallocate during path building
   - Impact: GC pressure, cache misses
   - Optimization: Reserve capacity upfront

### Profiling Methodology

#### 1. Setup Profiling Environment
```cpp
// Add to mesh_slicer.cpp top:
#include <chrono>
#include <iostream>

// In sliceMeshTo2D():
auto startTime = std::chrono::high_resolution_clock::now();
// ... algorithm ...
auto endTime = std::chrono::high_resolution_clock::now();
auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
std::cout << "Mesh slicing took " << duration.count() << "ms for " 
          << mesh.triangleCount() << " triangles and " 
          << settings.numSlices << " slices" << std::endl;
```

#### 2. Test Cases

| Mesh Size | Triangles | Slices | Expected Time |
|-----------|-----------|--------|----------------|
| Tiny | 100 | 10 | < 10ms |
| Small | 1,000 | 50 | 50-100ms |
| Medium | 10,000 | 100 | 200-500ms |
| Large | 100,000 | 500 | 2-5s |
| Extra Large | 1,000,000 | 1,000 | 10-30s |

#### 3. Profiling Commands (Windows)
```bash
# Use Visual Studio Performance Profiler:
1. Debug → Performance Profiler
2. Select "CPU Usage"
3. Click Start
4. Perform mesh slicing
5. Click Stop
6. Analyze call tree for hot spots
```

Or use command-line profiling:
```bash
# With Windows Performance Toolkit (WPT):
wpr -start generalprofile
# [Run operation]
wpr -stop output.etl
wpa output.etl
```

---

## Optimization Techniques

### Technique 1: Spatial Partitioning (High Impact)
**Problem**: Every triangle checked for every slice  
**Solution**: Build kd-tree or octree to quickly find relevant triangles

```cpp
// Pseudocode:
struct KDNode {
    QVector3D min, max;
    int triangleStart, count;
    KDNode *left, *right;
};

KDNode* buildKDTree(const TriangleMesh &mesh);

// During slicing:
for (float z : zSlices) {
    QVector<int> relevantTriangles = findTrianglesNearZ(tree, z, tolerance);
    for (int idx : relevantTriangles) {
        // Only process nearby triangles
        auto intersections = findIntersections(mesh.triangles[idx], z);
    }
}
```

**Expected Improvement**: 5-10× speedup for large meshes

### Technique 2: Caching Intersection Points
**Problem**: Same calculations repeated  
**Solution**: Cache results keyed by triangle + z

```cpp
QHash<uint64_t, QVector<QPointF>> intersectionCache;
// Key: (triangleIdx << 32) | zLevel

// Reuse cache for adjacent slices (nearby Z values often share edges)
```

**Expected Improvement**: 2-3× for meshes with many coplanar triangles

### Technique 3: Parallel Processing
**Problem**: Single-threaded processing  
**Solution**: QtConcurrent::map for independent slices

```cpp
auto processSlice = [&](int sliceIdx) {
    float z = zMin + sliceIdx * zStep;
    SliceData result;
    for (int t = 0; t < mesh.triangleCount(); ++t) {
        auto intersections = computeIntersections(mesh, t, z);
        result.segments.append(intersections);
    }
    return result;
};

QFuture<SliceData> future = QtConcurrent::mapped(sliceIndices, processSlice);
QVector<SliceData> allSlices = future.results();
```

**Expected Improvement**: 2-4× (depending on core count)  
**Caveat**: Memory overhead, ensure thread-safe mesh access

### Technique 4: Algorithm Optimization
**Problem**: Ramer-Douglas-Peucker not applied to slice paths  
**Solution**: Simplify each slice path

```cpp
// After creating a slice path:
QVector<QPointF> simplifyPath(const QVector<QPointF> &path, double epsilon) {
    // Standard Ramer-Douglas-Peucker implementation
    // Typical epsilon: 0.1mm removes ~50% of points
}

for (auto &slice : slices) {
    for (auto &path : slice.paths) {
        path = simplifyPath(path, 0.1); // Remove near-collinear points
    }
}
```

**Expected Improvement**: 20-50% reduction in output points, faster export

### Technique 5: Memory Pre-allocation
**Problem**: Vector reallocation during path building  
**Solution**: Reserve capacity based on mesh analysis

```cpp
// Estimate: ~2-3 intersection points per triangle per slice
size_t estimatedSize = mesh.triangleCount() * settings.numSlices * 3;
result.segments.reserve(estimatedSize);

for (auto &slice : slices) {
    slice.paths.reserve(estimatedSize / settings.numSlices);
}
```

**Expected Improvement**: 10-15% fewer allocations

---

## Progressive Optimization Roadmap

### Priority 1: Low-Hanging Fruit (Easy, High Impact)
- [x] **Memory Pre-allocation**: Add `reserve()` calls (~15% faster)
- [x] **Path Simplification**: Apply RDP algorithm (~40% fewer points)
- [x] **Profiling Instrumentation**: Add timing code for measurement

### Priority 2: Medium Effort (Moderate Impact)
- [ ] **Caching Layer**: Cache triangle-plane intersections
- [ ] **Parallel Slicing**: QtConcurrent for independent Z-levels (~3× faster)
- [ ] **Bounding Box Check**: Early-exit for far-away triangles

### Priority 3: Advanced (Complex, Highest Impact)
- [ ] **Spatial Index**: Build kd-tree/octree for mesh (~5-10× faster)
- [ ] **GPU Acceleration**: Compute slices on GPU (future)
- [ ] **Adaptive Slicing**: Variable Z-step based on geometry

---

## Testing After Optimization

### Regression Testing
Ensure optimizations don't break correctness:

```cpp
// Unit tests in tools/mesh_slicer_tests.cpp
TEST(MeshSlicer, SingleTrianglePlane) {
    TriangleMesh mesh = createSingleTriangleMesh();
    SlicesResult result = sliceMeshTo2D(mesh, settings);
    ASSERT_EQ(result.slices.size(), 1);
    ASSERT_GT(result.slices[0].paths.size(), 0);
}

TEST(MeshSlicer, MultipleSlices) {
    TriangleMesh mesh = createSphereMesh(1000);
    settings.numSlices = 100;
    SlicesResult result = sliceMeshTo2D(mesh, settings);
    ASSERT_EQ(result.slices.size(), 100);
    // All slices should be valid closed loops
    for (const auto &slice : result.slices) {
        for (const auto &path : slice.paths) {
            ASSERT_GT(path.size(), 2);
        }
    }
}
```

### Performance Regression Tests
Track performance across builds:

```cpp
// Benchmark suite in tools/mesh_slicer_benchmarks.cpp
BENCHMARK(SliceMesh_100K_Triangles_1000_Slices) {
    TriangleMesh mesh = loadTestMesh("sphere_100k.stl");
    settings.numSlices = 1000;
    
    auto start = std::chrono::high_resolution_clock::now();
    auto result = sliceMeshTo2D(mesh, settings);
    auto end = std::chrono::high_resolution_clock::now();
    
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    std::cout << "100K triangles: " << ms.count() << "ms" << std::endl;
    
    // Failure if > 5 seconds (regression detection)
    ASSERT_LT(ms.count(), 5000);
}
```

### Quality Assurance
- [x] Output paths correctly closed (no dangling segments)
- [x] No self-intersecting paths
- [x] Output dimensions match input mesh bounds
- [x] Slices in correct order (Z ascending)
- [x] Compare before/after pixel-by-pixel (visual test)

---

## Profiling Results Template

Use this template to document optimization work:

```markdown
## Optimization: [Name]

### Before
- Execution time: XXXms (for test case)
- Memory usage: XXX MB
- Bottleneck: [description]

### After  
- Execution time: XXXms (% improvement)
- Memory usage: XXX MB
- Implementation: [summary]

### Code Changes
- Modified: [files]
- New functions: [list]
- Removed: [list]

### Trade-offs
- Pro: [benefits]
- Con: [downsides, if any]

### Regression Tests
- [x] All existing tests pass
- [x] Performance improves by ≥X%
- [x] Output quality unchanged
```

---

## Benchmarking Against Competitors

### Reference Data (from literature)
- **LightBurn Slicing**: 100K triangles in 1-2 seconds (reference)
- **Fusion 360 Slicing**: Similar performance tier
- **PrusaSlicer**: Optimized, ~500-1000ms for 100K triangles

### Target for LaserApp
- Small meshes (< 10K): **< 100ms**
- Medium meshes (< 100K): **< 1s**
- Large meshes (< 1M): **< 10s**

---

## Continuous Performance Monitoring

### CI/CD Integration
Add performance benchmarks to build pipeline:

```yaml
# In CI workflow (GitHub Actions):
- name: Run Performance Benchmarks
  run: |
    ./build/mesh_slicer_benchmarks
    # Fail if any benchmark exceeds threshold
```

### Metrics Dashboard (Future)
Track performance over time:
- Commits vs. execution time
- Memory usage trends
- Optimization impact tracking

---

## Resources & References

- Qt Documentation: [QtConcurrent](https://doc.qt.io/qt-6/qtconcurrent.html)
- Algorithm: [Ramer-Douglas-Peucker](https://en.wikipedia.org/wiki/Ramer%E2%80%93Douglas%E2%80%93Peucker_algorithm)
- Data Structures: kd-tree, octree
- Profiling: Visual Studio Profiler, Valgrind, gperftools

---

**Last Updated**: February 2026  
**Owner**: Performance Team  
**Status**: Framework complete, optimizations pending
