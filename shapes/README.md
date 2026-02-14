# LaserApp Shape Library

This directory contains built-in shapes for the Shape Library.

## Organization

Each subfolder represents a **category** that appears in the Shape Library:

- **Geometric**: Basic geometric shapes (hexagons, stars, gears, etc.)
- **Arrows**: Directional arrows and pointing indicators
- **Symbols**: Common symbols (heart, infinity, etc.)
- **Decorative**: Ornamental shapes and flourishes

## Adding New Shapes

1. Create a new category folder if needed (e.g., `Animals/`, `Borders/`)
2. Add `.svg` files to the appropriate category folder
3. Use descriptive filenames (they appear as tooltips)
4. Restart LaserApp to see new shapes

## SVG Requirements

- Must be valid SVG files with `.svg` extension
- Should contain vector paths (not rasterized images)
- Any size - shapes are automatically scaled to 20mm when inserted
- Simpler shapes (fewer paths) work better

## Recommended Sources

Download free SVG files from:
- **SVGRepo**: https://www.svgrepo.com/
- **Flaticon**: https://www.flaticon.com/
- **The Noun Project**: https://thenounproject.com/

## Example Structure

```
shapes/
├── Geometric/
│   ├── hexagon.svg
│   ├── star-5.svg
│   └── gear.svg
├── Arrows/
│   ├── arrow-right.svg
│   └── double-arrow.svg
├── Symbols/
│   ├── heart.svg
│   └── infinity.svg
└── Decorative/
    └── flourish.svg
```

## Tips

- Group related shapes in meaningful categories
- Use lowercase-with-dashes for filenames
- Test shapes on scrap material first
- Keep backup copies of custom additions

For more detailed documentation, see `SHAPE_LIBRARY.md` in the application root directory.
