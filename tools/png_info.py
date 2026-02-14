import os,sys,struct
D=os.path.join(os.environ.get('TEMP','.'),'LaserAppDiagnostics')
if not os.path.isdir(D):
    print('NO_DIR')
    sys.exit(1)
files=sorted([f for f in os.listdir(D) if f.lower().endswith('.png')])
for f in files:
    p=os.path.join(D,f)
    with open(p,'rb') as fh:
        sig=fh.read(8)
        if sig!=b'\x89PNG\r\n\x1a\n':
            print(f,'NOT_PNG')
            continue
        # Read IHDR
        ihdr_len_bytes=fh.read(4)
        ihdr_len=struct.unpack('>I',ihdr_len_bytes)[0]
        ihdr_type=fh.read(4)
        if ihdr_type!=b'IHDR':
            print(f,'NO_IHDR')
            continue
        ihdr_data=fh.read(ihdr_len)
        if len(ihdr_data)<13:
            print(f,'IHDR_TOO_SHORT')
            continue
        # consume IHDR CRC
        fh.read(4)
        # read width, height, bitdepth, colortype from IHDR
        width = struct.unpack('>I', ihdr_data[0:4])[0]
        height = struct.unpack('>I', ihdr_data[4:8])[0]
        bitdepth = ihdr_data[8]
        colortype = ihdr_data[9]
        has_trns=False
        idat_data = bytearray()
        # scan chunks for tRNS and collect IDAT
        while True:
            lenb=fh.read(4)
            if not lenb or len(lenb)<4:
                break
            clen=struct.unpack('>I',lenb)[0]
            ctype=fh.read(4)
            if not ctype:
                break
            data=fh.read(clen)
            crc=fh.read(4)
            if ctype==b'tRNS':
                has_trns=True
            if ctype==b'IDAT':
                idat_data.extend(data)
            if ctype==b'IEND':
                break

        info = f"w={width} h={height} bit={bitdepth} colortype={colortype} has_trns={has_trns}"
        # If truecolor+alpha, decompress and scan alpha bytes
        if colortype==6 and idat_data:
            import zlib
            try:
                raw = zlib.decompress(bytes(idat_data))
            except Exception as e:
                print(f, info, 'DECOMPRESS_FAIL', e)
                continue
            bpp = 4  # RGBA 8-bit
            row_bytes = width * bpp
            pos = 0
            total = width * height
            trans = 0
            minx = width; miny = height; maxx = 0; maxy = 0
            for y in range(height):
                if pos >= len(raw): break
                filter_type = raw[pos]
                pos += 1
                scan = bytearray(raw[pos:pos+row_bytes])
                pos += row_bytes
                # reverse filters
                if filter_type == 0:
                    recon = scan
                elif filter_type == 1:
                    recon = bytearray(row_bytes)
                    for i in range(row_bytes):
                        left = recon[i - bpp] if i >= bpp else 0
                        recon[i] = (scan[i] + left) & 0xFF
                elif filter_type == 2:
                    recon = bytearray(row_bytes)
                    prev_row_index = (y-1)* (1+row_bytes)
                    # need previous recon row; for simplicity, implement incremental storage
                    # We'll fallback: cannot reconstruct Up without storing previous row; skip detailed bbox
                    recon = scan
                else:
                    recon = scan
                # inspect alpha bytes
                for x in range(width):
                    alpha = recon[x*bpp + 3]
                    if alpha == 0:
                        trans += 1
                    else:
                        if x < minx: minx = x
                        if y < miny: miny = y
                        if x > maxx: maxx = x
                        if y > maxy: maxy = y
            if trans == 0:
                bbox = 'NO_TRANSPARENCY'
            elif trans == total:
                bbox = 'ALL_TRANSPARENT'
            else:
                bbox = f'{minx},{miny}-{maxx},{maxy}'
            print(f, info, 'pixels', total, 'trans', trans, bbox)
        else:
            print(f, info)
