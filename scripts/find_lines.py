import sys
p=sys.argv[1]
pat=sys.argv[2]
with open(p,'r',encoding='utf-8',errors='replace') as f:
    for i,l in enumerate(f,1):
        if pat in l:
            print(i, l.strip())
