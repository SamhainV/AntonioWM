from PIL import Image,ImageDraw,ImageFont,ImageFilter
import numpy as np
from functools import lru_cache
W,H=1600,960
y,x=np.mgrid[:H,:W];x=x/W;y=y/H
bg=np.zeros((H,W,3))+[11,19,44]
for a,b,c,d,col in [(0,.3,.45,.6,[25,66,103]),(.88,.9,.45,.5,[81,31,104]),(.64,0,.4,.45,[33,34,87])]:
 bg+=np.exp(-((x-a)/c)**2-((y-b)/d)**2)[:,:,None]*col
for j,col in enumerate([[67,174,229],[93,118,232],[168,112,251],[224,138,195]]):
 z=y-(.25+.15*j+.22*np.sin(x*5+j*.7)+x*.19)
 bg+=np.where(z>0,np.exp(-z*12),.23*np.exp(z*24))[:,:,None]*np.array(col)*.57
bg=Image.fromarray(np.uint8(bg.clip(0,255)))
blur=bg.filter(ImageFilter.GaussianBlur(26))
white='#f6f8ff';mut='#bac7dd';blue='#8edaff';sel='#285681'
@lru_cache(None)
def font(n,b):return ImageFont.truetype('/usr/share/fonts/truetype/noto/NotoSans-'+('SemiBold' if b else 'Regular')+'.ttf',n)
def t(x,y,s,n=16,c=white,b=False,a='l'):d.text((x,y),s,c,font(n,b),anchor=a+'m')
def r(x,y,w,h,k,c,o=None):d.rounded_rectangle((x,y,x+w-1,y+h-1),k,c,o)
def card(x,y,w,h,k=24):
 m=Image.new('L',im.size);ImageDraw.Draw(m).rounded_rectangle((x,y,x+w-1,y+h-1),k,230)
 im.paste((1,5,20),(0,0,W,H),m.filter(ImageFilter.GaussianBlur(23)))
 im.paste(Image.blend(blur,Image.new('RGB',im.size,(14,23,41)),.83),(0,0),m)
 r(x,y,w,h,k,None,'#63718b')
def icon(x,y,i,n):
 p=Image.open('/usr/share/icons/hicolor/128x128/apps/'+apps[i][0]+'.png').convert('RGBA').resize((n,n),Image.Resampling.LANCZOS)
 im.paste(p,(x-n//2,y-n//2),p)
apps=[('firefox-esr','Firefox','Navegador web'),('thunderbird','Thunderbird','Correo y calendario'),('spotify-client','Spotify','Música y pódcasts'),('gimp','GIMP','Editor de imágenes'),('libreoffice-writer','Writer','Procesador de textos'),('vlc','VLC','Reproductor multimedia'),('libreoffice-calc','Calc','Hojas de cálculo'),('google-chrome','Chrome','Navegador web'),('dosbox','DOSBox','Emulador de DOS'),('libreoffice-draw','Draw','Dibujo vectorial'),('flameshot','Flameshot','Capturas de pantalla'),('libreoffice-impress','Impress','Presentaciones'),('libreoffice-base','Base','Bases de datos'),('libreoffice-math','Math','Fórmulas matemáticas'),('timeshift','Timeshift','Copias del sistema')]
def search(x,y,c=blue):
 d.ellipse((x-9,y-9,x+4,y+4),outline=c,width=2);d.line((x+3,y+3,x+9,y+9),c,2)
def grid(x,y,ids,dx,n,cols,dy):
 for j,i in enumerate(ids):
  a=x+j%cols*dx;b=y+j//cols*dy
  if j==0 and mode=='B' and i==0:r(a-dx//2+3,b-n//2-9,dx-6,n+47,15,sel,'#5995c1')
  icon(a,b,i,n);t(a,b+n//2+15,apps[i][1],14,white,True,'m')
def rows(y,ids):
 for j,i in enumerate(ids):
  a=y+j*64
  if not j:r(L,a,R-L,61,13,sel,'#5489b6');t(R-20,a+30,'Enter',13,blue,True,'r')
  icon(L+34,a+30,i,40);t(L+68,a+19,apps[i][1],17,white,True);t(L+68,a+41,apps[i][2],14,mut)
def menu():
 card(10,469,296,452,17)
 for j,(s,g) in enumerate(zip(['Acerca de AntonioWM','Configuración','Recargar configuración','Abrir lanzador','Bloquear pantalla','Suspender','Hibernar','Cerrar sesión…','Reiniciar…','Apagar…'],'ⓘ⚙↻⌕▣☾❄⇥↺⏻')):
  a=500+j*40+(15 if j>=4 else 0)+(15 if j>=7 else 0)
  if j in [4,7]:d.line((30,a-28,284,a-28),'#46526b')
  if j==1:r(19,a-18,278,37,9,sel)
  if j==3:search(40,a);t(284,a,'Super + Espacio',12,mut,False,'r')
  elif j==0:d.ellipse((31,a-9,49,a+9),outline=blue,width=2);t(40,a,'i',13,blue,True,'m')
  elif j==4:d.arc((35,a-9,45,a+3),180,360,blue,2);r(33,a-2,15,11,2,None,blue)
  elif j==9:d.arc((32,a-8,48,a+8),-60,240,blue,2);d.line((40,a-10,40,a),blue,2)
  else:d.text((40,a),g,blue,ImageFont.truetype('DejaVuSans.ttf',20),anchor='mm')
  t(62,a,s,15)
 r(0,932,W,28,0,'#252a2f')
 a=4
 for j,(s,w) in enumerate(zip(['AntonioWM','','1','2','3','4','Chrome','Terminal','Archivos','Firefox  —  Inicio','Terminal'],[92,32,26,26,26,26,78,78,78,190,154])):
  r(a,935,w,22,2,'#536b7c' if j in (0,2) else '#405666' if j==9 else '#30363c')
  if j==1:search(a+16,946)
  else:t(a+w//2,946,s,12,white,False,'m')
  a+=w+4
 t(1568,946,'18:42',13,white,True,'m')
 for j in range(3):d.arc((1490+j*4,939+j*4,1514-j*4,963-j*4),225,315,white,2)
for mode,w,h in [('A',644,526),('B',920,684),('C',766,606)]:
 im=bg.copy();d=ImageDraw.Draw(im);menu()
 X=(W-w)//2;Y=(932-h)//2;L=X+24;R=X+w-24
 card(X,Y,w,h)
 r(L,Y+23,w-48,60,15,'#101b31','#7292b4');search(L+28,Y+53)
 t(L+55,Y+52,{'A':'Buscar aplicaciones','B':'Buscar en aplicaciones','C':'o'}[mode],21,white if mode=='C' else mut)
 if mode=='C':d.line((L+70,Y+41,L+70,Y+65),blue,2)
 for j in range(2):
  a=R-81+j*37;b=Y+35
  if (mode=='A')==bool(j):r(a,b,35,35,8,'#374f70')
  for k in range(3 if j else 4):
   if j:r(a+9,b+10+6*k,17,2,1,white)
   else:r(a+10+9*(k%2),b+10+9*(k//2),6,6,1,white)
 def label(y,s):t(L+5,Y+y,s,16,white,True)
 if mode=='A':
  label(115,'Favoritas');rows(Y+140,[0,1,2,3,4])
 elif mode=='B':
  label(116,'Favoritas');grid(L+73,Y+182,range(6),145,72,6,120)
  d.line((L,Y+269,R,Y+269),'#485673');label(302,'Aplicaciones')
  t(R-8,Y+302,'Todas     /     Internet     /     Oficina     /     Multimedia',14,mut,False,'r')
  grid(L+73,Y+377,[12,6,7,8,9,0,10,3,11,13,2,1],145,78,6,134)
  r(R,Y+347,4,125,2,'#7689a7')
 else:
  label(115,'Favoritas');grid(L+60,Y+173,range(6),119,58,6,100)
  d.line((L,Y+250,R,Y+250),'#485673');label(279,'Primeros resultados');t(R-6,Y+279,'Ver todos   ›',14,mut,False,'r')
  rows(Y+300,[0,1,2,7])
 a=Y+h-42;d.line((L,a,R,a),'#485673')
 t(L+5,a+20,'Tab   Navegar         Enter   Abrir         Clic derecho   Favoritos',13,mut)
 t(R-5,a+20,'Esc   Cerrar',13,mut,False,'r')
 im.save(mode+'.png');im.resize((800,480)).save('/tmp/awm'+mode+'.png')
