import sys
p=sys.argv[1]
with open(p,'rb') as f:
    b=f.read(600)
print(b.decode('utf-8',errors='replace'))
