# Shape Library Documentation

## Overview

The Shape Library in LaserApp allows you to quickly insert pre-defined shapes into your workspace. The library supports both built-in shapes and custom user shapes with search and category filtering.

## Directory Structure

### Built-in Shapes

Built-in shapes are stored in the application's `shapes/` directory:

```
LaserApp.exe
└── shapes/
    ├── Animals/
    │   ├── cat.svg
    │   ├── dog.svg
    │   └── bird.svg
    ├── Arrows/
    │   ├── arrow-left.svg
    │   ├── arrow-right.svg
    │   └── arrow-up.svg
    ├── Symbols/
    │   ├── heart.svg
    │   ├── star.svg
    │   └── circle.svg
    └── Decorative/
        ├── flourish-1.svg
        └── border-corner.svg
```

Each subfolder name becomes a **category** in the library. Organize your SVG files by category for easier browsing.

### Custom User Shapes

Custom shapes are stored in the user's application data directory:

- **Windows**: `%APPDATA%/LaserApp/user_shapes/`
- **macOS**: `~/Library/Application Support/LaserApp/user_shapes/`
- **Linux**: `~/.local/share/LaserApp/user_shapes/`

Custom shapes don't support subcategories - all files in this directory appear in the "Custom" category.

## Adding Built-in Shapes

1. Create a category folder in `shapes/` (e.g., `shapes/MyCategory/`)
2. Add SVG files to that folder
3. Restart LaserApp to see the new shapes

**Recommended Sources:**
- [SVGRepo](https://www.svgrepo.com/) - Free SVG icons and vectors
- [Flaticon](https://www.flaticon.com/) - Icon marketplace
- [The Noun Project](https://thenounproject.com/) - Icon library

## Adding Custom Shapes

There are two ways to add custom shapes:

### Method 1: Drag and Drop
1. Open the Shape Library (View → Shape Library)
2. Drag one or more `.svg` files from your file browser
3. Drop them onto the Shape Library panel
4. The shapes are automatically copied to your custom shapes folder

### Method 2: Import Button
1. Open the Shape Library
2. Click the **"Import Custom Shape"** button
3. Select one or more `.svg` files from the file dialog
4. The shapes are copied to your custom shapes folder

### Method 3: Manual Copy
1. Navigate to your user shapes directory (see paths above)
2. Copy `.svg` files directly into the folder
3. Refresh the Shape Library or restart LaserApp

## Using the Shape Library

### Search
Type in the search box to filter shapes by name. Search is case-insensitive and matches partial names.

### Category Filter
Use the category dropdown to show only shapes from a specific category, or select "All" to see everything.

### Inserting Shapes
- **Double-click** a shape thumbnail to insert it into your workspace
- The shape is scaled to 20mm and placed at the center of your work area
- The shape is added to the currently selected layer
- You can immediately move, rotate, or scale the inserted shape

## SVG File Requirements

- **Format**: Must be valid SVG files with `.svg` extension
- **Content**: Should contain vector paths (not rasterized images)
- **Size**: Any size - shapes are automatically scaled to 20mm on insertion
- **Complexity**: Simple shapes work best for laser cutting/engraving

## Tips

- **Naming**: Use descriptive filenames - they appear as tooltips in the library
- **Organization**: Group related shapes in category folders
- **Simplicity**: Simpler shapes (fewer paths) are faster to process
- **Testing**: Always test a shape on scrap material before the final workpiece
- **Backup**: Keep backups of your custom shapes folder

## Troubleshooting

**Shape doesn't appear in library:**
- Make sure the file has a `.svg` extension
- Check that the SVG file is valid (try opening in a browser)
- Restart LaserApp or refresh the library

**Shape looks wrong after insertion:**
- The SVG may contain unsupported features (gradients, filters, etc.)
- Try simplifying the SVG in a vector editor first
- Ensure the SVG uses paths, not raster images

**Search isn't finding my shape:**
- Search matches filenames only (without extension)
- Check your spelling and try partial matches
- Use the category filter to narrow down results

## Examples

### Good Shape Filename Examples
```
heart-simple.svg
arrow-double-left.svg
star-5-point.svg
celtic-knot.svg
```

### Category Organization Example
```
shapes/
├── Animals/          (wildlife, pets, insects)
├── Arrows/           (directional, decorative)
├── Borders/          (corners, edges, frames)
├── Flowers/          (botanical, decorative)
├── Geometric/        (circles, polygons, patterns)
├── Holiday/          (seasonal, celebrations)
├── Symbols/          (icons, logos, emblems)
└── Text/             (letters, numbers, fonts)
```
