# Annota il disassemblato di libIppCore.so sostituendo le chiamate alla PLT con i nomi delle funzioni importate.
# Uso: llvm-objdump -d --triple=thumbv5te libIppCore.so > ipp.s; python3 plt.py libIppCore.so ipp.s ipp2.s
# Nota: 0xfb5c (inizio delle voci PLT) vale per la versione 3.0.012 della libreria.
import sys,re,subprocess
lib,asm,out=sys.argv[1:4]
rel=[l.split()[-1] for l in subprocess.run(['llvm-objdump','-R',lib],capture_output=True,text=True).stdout.splitlines() if 'JUMP_SLOT' in l]
m={0xfb5c+12*i:n for i,n in enumerate(rel)}
def f(mo):
    a=int(mo.group(1),16); return '<%s>'%m.get(a,mo.group(0))
t=open(asm).read()
t=re.sub(r'blx\t0x([0-9a-f]+) <\.plt\+0x[0-9a-f]+>',lambda mo:'blx\t'+f(mo),t)
open(out,'w').write(t)
