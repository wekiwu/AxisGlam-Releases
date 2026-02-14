import sys
p=sys.argv[1]
with open(p,'rb') as f:
    b=f.read(400)
print(repr(b[:400]))
