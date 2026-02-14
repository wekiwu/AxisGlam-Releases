#!/usr/bin/env python3
"""
Simplify an SVG for structured import by removing filters/masks/clipPaths
and extracting embedded PNG data: URIs to external files.

Usage:
  python scripts/simplify_svg.py INPUT_SVG OUTPUT_SVG

The script writes extracted images to an `images/` directory alongside the output.
"""
import sys
import os
import base64
import hashlib
import xml.etree.ElementTree as ET

SVG_NS = 'http://www.w3.org/2000/svg'
XLINK_NS = 'http://www.w3.org/1999/xlink'
NSMAP = {'svg': SVG_NS, 'xlink': XLINK_NS}

def qname(ns, tag):
    return '{%s}%s' % (ns, tag)

def ensure_dir(path):
    if not os.path.exists(path):
        os.makedirs(path, exist_ok=True)

def extract_embedded_images(root, out_images_dir):
    count = 0
    # look for <image> elements in the SVG namespace
    for img in list(root.findall('.//' + qname(SVG_NS, 'image'))):
        href = img.get(qname(XLINK_NS, 'href')) or img.get('href') or img.get('xlink:href')
        if not href:
            continue
        if href.startswith('data:image/png;base64,') or href.startswith('data:image/jpeg;base64,'):
            comma = href.find(',')
            header = href[5:comma]
            b64 = href[comma+1:]
            try:
                data = base64.b64decode(b64)
            except Exception:
                continue
            # name by SHA1 so repeated identical images reuse the same file
            h = hashlib.sha1(data).hexdigest()
            ext = '.png' if 'png' in header else '.jpg'
            fname = f'image_{h}{ext}'
            outpath = os.path.join(out_images_dir, fname)
            if not os.path.exists(outpath):
                with open(outpath, 'wb') as f:
                    f.write(data)
            # update element href to relative path
            rel = os.path.join(os.path.basename(out_images_dir), fname)
            # remove xlink namespace attribute if present, set plain href
            try:
                if qname(XLINK_NS, 'href') in img.attrib:
                    del img.attrib[qname(XLINK_NS, 'href')]
            except Exception:
                pass
            img.set('href', rel)
            count += 1
    return count

def remove_defs_features(root):
    removed = 0
    # Remove any filter/mask/clipPath elements under defs
    for defs in list(root.findall('.//' + qname(SVG_NS, 'defs'))):
        for child in list(defs):
            tag = child.tag
            if tag.endswith('filter') or tag.endswith('mask') or tag.endswith('clipPath') or tag.endswith('feColorMatrix'):
                defs.remove(child)
                removed += 1
    # Remove standalone <filter>, <mask>, <clipPath> anywhere
    for tagname in ('filter','mask','clipPath'):
        for el in list(root.findall('.//' + qname(SVG_NS, tagname))):
            # ElementTree doesn't provide getparent; clearing is safest cross-version
            el.clear()
            removed += 1
    return removed

def strip_attributes(root):
    # Remove attributes that reference defs: filter, mask, clip-path, clipPath
    removed = 0
    for el in root.iter():
        for attr in list(el.attrib.keys()):
            val = el.attrib.get(attr)
            if not val:
                continue
            if 'url(#' in val or attr.lower() in ('filter','mask','clip-path','clippath'):
                del el.attrib[attr]
                removed += 1
            else:
                # strip inline style tokens like filter:url(#...)
                if 'filter:url(' in val or 'mask:url(' in val:
                    new = val
                    new = new.replace("filter:url(#", '')
                    new = new.replace("mask:url(#", '')
                    import re
                    new = re.sub(r'url\(#.*?\)', '', new)
                    if new != val:
                        el.attrib[attr] = new
                        removed += 1
    return removed

def main():
    if len(sys.argv) < 3:
        print('Usage: simplify_svg.py input.svg output.svg')
        return 1
    inp = sys.argv[1]
    out = sys.argv[2]
    if not os.path.exists(inp):
        print('Input not found:', inp)
        return 2
    tree = ET.parse(inp)
    root = tree.getroot()
    out_dir = os.path.dirname(out) or '.'
    images_dir = os.path.join(out_dir, 'images')
    ensure_dir(images_dir)

    img_count = extract_embedded_images(root, images_dir)
    defs_removed = remove_defs_features(root)
    attrs_removed = strip_attributes(root)

    tree.write(out, encoding='utf-8', xml_declaration=True)
    print(f'Wrote simplified SVG: {out}')
    print(f'Extracted images: {img_count}, defs cleared: {defs_removed}, attributes stripped: {attrs_removed}')
    return 0

if __name__ == '__main__':
    sys.exit(main())
