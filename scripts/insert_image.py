#!/usr/bin/env python3
import sys, os
import xml.etree.ElementTree as ET
SVG_NS='http://www.w3.org/2000/svg'
XLINK_NS='http://www.w3.org/1999/xlink'
ET.register_namespace('',SVG_NS)
ET.register_namespace('xlink',XLINK_NS)

def qname(ns,tag):
    return '{%s}%s' % (ns,tag)

if __name__=='__main__':
    if len(sys.argv)<3:
        print('Usage: insert_image.py simplified.svg image.png')
        sys.exit(2)
    simp=sys.argv[1]
    img=sys.argv[2]
    if not os.path.exists(simp) or not os.path.exists(img):
        print('Files missing')
        sys.exit(3)
    tree=ET.parse(simp)
    root=tree.getroot()
    # find first top-level g with transform (the one we saw)
    g1=None
    for c in root:
        if c.tag==qname(SVG_NS,'g'):
            g1=c
            break
    if g1 is None:
        print('No top group found')
        sys.exit(4)
    # find its first child group
    target=None
    for c in g1:
        if c.tag==qname(SVG_NS,'g'):
            target=c
            break
    if target is None:
        target=g1
    # create image element with approximate placement (from earlier app logs)
    img_el=ET.Element(qname(SVG_NS,'image'))
    img_el.set('href', os.path.basename(img))
    img_el.set('x','4.37766')
    img_el.set('y','6.30009')
    img_el.set('width','175.494')
    img_el.set('height','172.085')
    target.insert(0,img_el)
    tree.write(simp,encoding='utf-8',xml_declaration=True)
    print('Inserted image',img,'into',simp)
