#!/usr/bin/env python3
"""
Rasterize the first embedded image+mask group from the original SVG using cairosvg,
produce a PNG with alpha, and replace the simplified SVG's image href to point to the new PNG.

Usage:
  python scripts/rasterize_masked.py ORIGINAL_SVG SIMPLIFIED_SVG OUTPUT_PNG
"""
import sys, os
import xml.etree.ElementTree as ET
import shutil
from copy import deepcopy

SVG_NS = 'http://www.w3.org/2000/svg'
XLINK_NS = 'http://www.w3.org/1999/xlink'
ET.register_namespace('', SVG_NS)
ET.register_namespace('xlink', XLINK_NS)

def qname(ns, tag):
    return '{%s}%s' % (ns, tag)

def build_parent_map(root):
    parent = {}
    for p in root.iter():
        for c in list(p):
            parent[c] = p
    return parent

def find_first_embedded_image(root):
    for img in root.findall('.//' + qname(SVG_NS, 'image')):
        href = img.get(qname(XLINK_NS, 'href')) or img.get('href') or img.get('xlink:href') or img.get('href')
        if href and href.startswith('data:image'):
            return img
    return None

def climb_to_top_group(img, parent_map):
    # climb until parent is the svg root
    cur = img
    ancestors = [cur]
    while cur in parent_map:
        cur = parent_map[cur]
        ancestors.append(cur)
    # ancestors[-1] should be svg root; pick the group child of svg that contains the image
    if len(ancestors) < 2:
        return img
    # find first ancestor which is direct child of svg (i.e., parent is root)
    root = ancestors[-1]
    for a in reversed(ancestors[:-1]):
        parent = parent_map.get(a)
        if parent == root:
            return a
    # fallback: return the image's immediate group ancestor if exists
    for a in ancestors:
        if a.tag.endswith('g'):
            return a
    return img

if __name__ == '__main__':
    if len(sys.argv) < 4:
        print('Usage: rasterize_masked.py ORIGINAL_SVG SIMPLIFIED_SVG OUTPUT_PNG')
        sys.exit(2)
    orig = sys.argv[1]
    simp = sys.argv[2]
    outpng = sys.argv[3]
    if not os.path.exists(orig) or not os.path.exists(simp):
        print('Input SVG missing')
        sys.exit(3)

    tree = ET.parse(orig)
    root = tree.getroot()
    parent_map = build_parent_map(root)
    img = find_first_embedded_image(root)
    if img is None:
        print('No embedded image found in original')
        sys.exit(4)

    top_group = climb_to_top_group(img, parent_map)
    # extract defs
    defs = root.find(qname(SVG_NS, 'defs'))

    # create minimal svg
    # create svg element (don't set xmlns explicitly to avoid duplicates)
    svg_attrib = {}
    for a in ('viewBox','width','height'):
        v = root.get(a)
        if v:
            svg_attrib[a] = v
    newroot = ET.Element(qname(SVG_NS,'svg'), svg_attrib)
    if defs is not None:
        # deepcopy and remove any duplicate xmlns attributes to avoid parser errors
        dcopy = deepcopy(defs)
        for el in dcopy.iter():
            for a in list(el.attrib.keys()):
                if a == 'xmlns' or a.startswith('xmlns:') or a.startswith('{http://www.w3.org/2000/xmlns}'): 
                    del el.attrib[a]
        newroot.append(dcopy)
    # append the top_group (deepcopy) and strip xmlns attrs to avoid duplicates
    gcopy = deepcopy(top_group)
    for el in gcopy.iter():
        for a in list(el.attrib.keys()):
            if a == 'xmlns' or a.startswith('xmlns:') or a.startswith('{http://www.w3.org/2000/xmlns}'):
                del el.attrib[a]
    newroot.append(gcopy)

    tmp_svg = outpng + '.tmp.svg'
    ET.ElementTree(newroot).write(tmp_svg, encoding='utf-8', xml_declaration=True)

    # rasterize using cairosvg
    try:
        import cairosvg
    except Exception as e:
        print('cairosvg import failed:', e)
        sys.exit(5)

    print('Rendering', tmp_svg, '->', outpng)
    cairosvg.svg2png(url=tmp_svg, write_to=outpng)
    print('Wrote', outpng)

    # replace first image href in simplified SVG to point to outpng
    s_tree = ET.parse(simp)
    s_root = s_tree.getroot()
    replaced = False
    for s_img in s_root.findall('.//' + qname(SVG_NS, 'image')):
        href = s_img.get(qname(XLINK_NS, 'href')) or s_img.get('href') or s_img.get('xlink:href')
        if href and 'images/image_' in href:
            # set to relative path
            rel = os.path.basename(outpng)
            s_img.set('href', rel)
            # remove xlink if present
            if qname(XLINK_NS,'href') in s_img.attrib:
                del s_img.attrib[qname(XLINK_NS,'href')]
            replaced = True
            break
    if replaced:
        s_tree.write(simp, encoding='utf-8', xml_declaration=True)
        print('Updated simplified SVG to reference', rel)
    else:
        print('No matching image href found in simplified SVG to replace')

    # cleanup tmp svg
    try:
        os.remove(tmp_svg)
    except Exception:
        pass
    sys.exit(0)
