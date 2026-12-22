# tab.py pref.N sortie : table C des numeros souhaites
import sys
t=open(sys.argv[1],'rb').read()[:0x2000]
o=open(sys.argv[2],'w')
o.write("// Pen that suits each colour index best (0 = no wish). Made by tools/ct60/modele060/appr.c, see octets.inc.\nstatic const uint8_t pen_wish[0x2000] = {\n")
i=0
for r in range(0,0x2000,32): o.write("    "+",".join(map(str,t[r:r+32]))+",\n")
o.write("};\n")
