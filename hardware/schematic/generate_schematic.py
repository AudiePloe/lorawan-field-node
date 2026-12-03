"""Draws the 5-sheet field node schematic as a PDF with matplotlib.

Run: python3 generate_schematic.py  (needs matplotlib)
Writes field-node-schematic.pdf next to this script.
"""
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle, Polygon, Circle
from matplotlib.backends.backend_pdf import PdfPages

LW=1.4; INK='#111'; FS=9
N=5
def newsheet(num,title):
    fig=plt.figure(figsize=(14,9.5)); ax=fig.add_axes([0,0,1,1])
    ax.set_xlim(0,140); ax.set_ylim(0,95); ax.axis('off')
    ax.add_patch(Rectangle((2,2),136,91,fill=False,lw=2,ec=INK))
    ax.add_patch(Rectangle((2,2),136,10,fill=False,lw=1,ec=INK))
    ax.add_patch(Rectangle((82,2),56,10,fill=False,lw=1,ec=INK))
    ax.text(84,9.3,'LoRa field node: GPS, 12V battery, 24V float',fontsize=9.5,fontweight='bold',va='center')
    ax.text(84,6.3,f'Sheet {num} of {N}   LoRaWAN field node   Rev A   2026-11-10',fontsize=8,va='center')
    ax.text(84,3.8,'DRAFT. Partly bench tested. See hardware/wiring.md.',fontsize=8,va='center')
    ax.text(70,88,title,ha='center',fontsize=15,fontweight='bold')
    return fig,ax
def wire(ax,*pts,ls='-',c=INK):
    xs=[p[0] for p in pts]; ys=[p[1] for p in pts]
    ax.plot(xs,ys,color=c,lw=LW,ls=ls,solid_capstyle='butt')
def dot(ax,p): ax.add_patch(Circle(p,.55,fc=INK,ec=INK,zorder=5))
def term(ax,p,label,side='left'):
    ax.add_patch(Circle(p,.9,fc='white',ec=INK,lw=LW,zorder=5))
    ax.plot([p[0]-.5,p[0]+.5],[p[1]-.5,p[1]+.5],color=INK,lw=.8,zorder=6)
    dx=-1.6 if side=='left' else 1.6
    ax.text(p[0]+dx,p[1],label,fontsize=FS,ha='right' if side=='left' else 'left',va='center')
def gnd(ax,p):
    x,y=p; wire(ax,(x,y),(x,y-1.5)); 
    for i,w in enumerate([3,2,1]): wire(ax,(x-w/2*1.2,y-1.5-i*.8),(x+w/2*1.2,y-1.5-i*.8))
def box(ax,x,y,w,h,label,sub='',fs=10):
    ax.add_patch(Rectangle((x,y),w,h,fill=False,lw=LW+.3,ec=INK))
    ax.text(x+w/2,y+h+1.2,label,ha='center',fontsize=fs,fontweight='bold')
    if sub: ax.text(x+w/2,y+h/2,sub,ha='center',va='center',fontsize=8,color='#333')
def pin(ax,p,name,side,num=None):
    x,y=p
    if side=='l': ax.text(x+1,y,name,fontsize=8.5,va='center'); 
    else: ax.text(x-1,y,name,fontsize=8.5,va='center',ha='right')
def res(ax,cx,cy,vertical,ref,val,L=7):
    w,h=(2.6,L) if vertical else (L,2.6)
    ax.add_patch(Rectangle((cx-w/2,cy-h/2),w,h,fill=True,fc='white',lw=LW,ec=INK,zorder=3))
    if vertical:
        wire(ax,(cx,cy+h/2),(cx,cy+h/2+1)) ; wire(ax,(cx,cy-h/2),(cx,cy-h/2-1))
        ax.text(cx+2.2,cy+.9,ref,fontsize=FS,fontweight='bold',va='center'); ax.text(cx+2.2,cy-1.1,val,fontsize=FS,va='center')
    else:
        wire(ax,(cx-w/2,cy),(cx-w/2-1,cy)); wire(ax,(cx+w/2,cy),(cx+w/2+1,cy))
        ax.text(cx,cy+2.6,ref,fontsize=FS,fontweight='bold',ha='center'); ax.text(cx,cy-3.4,val,fontsize=FS,ha='center')
def fuse(ax,cx,cy,ref,val,L=9):
    ax.add_patch(Rectangle((cx-L/2,cy-1.3),L,2.6,fill=True,fc='white',lw=LW,ec=INK,zorder=3))
    wire(ax,(cx-L/2,cy),(cx+L/2,cy))
    ax.text(cx,cy+2.6,ref,fontsize=FS,fontweight='bold',ha='center'); ax.text(cx,cy-3.4,val,fontsize=FS,ha='center')
def cap(ax,cx,cy,ref,val):
    wire(ax,(cx,cy+3),(cx,cy+.6)); wire(ax,(cx-2.2,cy+.6),(cx+2.2,cy+.6))
    wire(ax,(cx-2.2,cy-.6),(cx+2.2,cy-.6)); wire(ax,(cx,cy-.6),(cx,cy-3))
    ax.text(cx+3,cy+.9,ref,fontsize=FS,fontweight='bold',va='center'); ax.text(cx+3,cy-1.1,val,fontsize=FS,va='center')
def diode_v(ax,cx,cy,ref,val,up=True):
    # triangle pointing up if up (anode bottom, cathode top)
    s=1.7
    if up: tri=[(cx-s,cy-s),(cx+s,cy-s),(cx,cy+s)]; bar=cy+s
    else: tri=[(cx-s,cy+s),(cx+s,cy+s),(cx,cy-s)]; bar=cy-s
    ax.add_patch(Polygon(tri,fill=True,fc='white',ec=INK,lw=LW,zorder=3))
    wire(ax,(cx-s,bar),(cx+s,bar))
    wire(ax,(cx,cy+s),(cx,cy+s+1.5)); wire(ax,(cx,cy-s),(cx,cy-s-1.5))
    ax.text(cx+3,cy+.9,ref,fontsize=FS,fontweight='bold',va='center'); ax.text(cx+3,cy-1.1,val,fontsize=FS,va='center')
def label(ax,x,y,t,**k):
    k.setdefault('fontsize',FS); ax.text(x,y,t,**k)
def wno(ax,x,y,t): 
    ax.text(x,y,t,fontsize=8,ha='center',va='center',bbox=dict(boxstyle='round,pad=.15',fc='#eef',ec='#335',lw=.6))
def notes(ax,lines,y=40,x=8,w=0):
    for i,t in enumerate(lines): ax.text(x,y-i*2.6,t,fontsize=8.5,va='top')

figs=[]
# ---------- Sheet 1: power from 12V battery
fig,ax=newsheet(1,'Power: 12 V battery to 5 V'); figs.append(fig)
term(ax,(16,65),'TB1-1 BAT+'); term(ax,(16,35),'TB1-2 BAT-')
wire(ax,(16,65),(28,65)); fuse(ax,33,65,'F1','1 A, 5x20 mm'); wire(ax,(37.5,65),(55,65))
wno(ax,23,67.5,'W1'); wno(ax,46,67.5,'W2')
dot(ax,(43,65)); wire(ax,(43,65),(43,54.2)); diode_v(ax,43,50,'','',up=True); wire(ax,(43,45.8),(43,35)); dot(ax,(43,35))
label(ax,39.5,51.5,'D2',fontsize=FS,fontweight='bold',ha='right'); label(ax,39.5,49,'SMBJ18A TVS',fontsize=FS,ha='right'); label(ax,39.5,46.8,'band to 12V+',fontsize=8,ha='right')
box(ax,55,45,32,26,'U1  LM2596 buck module','non-isolated\nIN 12V, OUT 5.0V\nset OUT before connecting TTGO')
pin(ax,(55,65),'VIN+','l'); pin(ax,(55,50),'VIN-','l'); pin(ax,(87,65),'VOUT+','r'); pin(ax,(87,50),'VOUT-','r')
wire(ax,(87,65),(125,65)); dot(ax,(105,65)); label(ax,126,65,'+5V',va='center',fontweight='bold')
label(ax,112,68,'to TTGO 5V pin (sheet 4)',ha='center'); wno(ax,96,67.5,'W4')
wire(ax,(16,35),(125,35)); wire(ax,(55,50),(50,50),(50,35)); dot(ax,(50,35))
wire(ax,(87,50),(92,50),(92,35)); dot(ax,(92,35)); wno(ax,30,37.5,'W3'); wno(ax,96,37.5,'W5')
label(ax,70,32,'node 0V = battery negative (TTGO GND, GPS GND)',ha='center')
gnd(ax,(125,35)); label(ax,126,35,'node 0V',va='center',fontweight='bold')
ax.add_patch(Rectangle((8,13),124,17,fill=False,lw=.8,ls='--',ec='#555'))
label(ax,10,28.2,'NOTES',fontweight='bold')
label(ax,10,25.6,'1. Node 0V is the BATTERY negative. It is NOT connected to the 24 V converter negative. Keep the two grounds separate (sheet 3 isolates the float signal).')
label(ax,10,23.1,'2. Take BAT+ and BAT- straight from the battery terminals, not from the solar controller load output, so a low-voltage cutoff cannot switch the node off.')
label(ax,10,20.6,'3. Set the buck to 5.0 V on a bench supply before wiring it to the TTGO. Do not join two 5 V sources when the TTGO is on USB.')
label(ax,10,18.1,'4. D2 sits after the fuse, so a failed TVS blows F1. SMBJ18A: stands off 18 V, clamps near 29 V. Charge voltage on a 12 V battery stays below 15 V.')
label(ax,10,15.6,'5. Node current draw is not measured. Check it with a meter in series and confirm the solar panel and battery can carry it.')
# ---------- Sheet 2: battery sense
fig,ax=newsheet(2,'12 V battery sense (divider to GPIO36)'); figs.append(fig)
term(ax,(17,70),'',side='left'); label(ax,15,70,'12V+ fused (sheet 1)',ha='right',va='center',fontsize=FS)
term(ax,(17,25),'',side='left'); label(ax,15,25,'node 0V = BAT-',ha='right',va='center',fontsize=FS)
wire(ax,(17,70),(45,70)); wno(ax,30,72.5,'W8')
res(ax,45,60,True,'R1','100 kohm',L=9)
wire(ax,(45,70),(45,64.5)); wire(ax,(45,55.5),(45,46)); dot(ax,(45,46))
wire(ax,(45,46),(95,46)); wno(ax,70,48.5,'W9  SENSE'); dot(ax,(65,46))
res(ax,45,35,True,'R2','22 kohm',L=9)
wire(ax,(45,46),(45,39.5)); wire(ax,(45,30.5),(45,25))
cap(ax,65,38,'C1','100 nF'); wire(ax,(65,46),(65,41)); wire(ax,(65,35),(65,25))
wire(ax,(17,25),(100,25)); dot(ax,(45,25)); dot(ax,(65,25)); wno(ax,30,27.5,'W10')
box(ax,95,22,28,36,'TTGO LoRa32 V2.1','ESP32')
pin(ax,(95,46),'GPIO36 (VP, input only)','l'); pin(ax,(95,25),'GND','l')
wire(ax,(100,25),(105,25)); gnd(ax,(105,25))
label(ax,8,16.5,'Divider ratio 22/(100+22) = 0.1803. 14.7 V in gives 2.65 V, under the ADC range with 11 dB attenuation.')
label(ax,8,14,'Divider draws about 0.1 mA. C1 smooths ADC noise. Trim BATT_CAL in firmware against a multimeter.')
# ---------- Sheet 3: float input, isolated
fig,ax=newsheet(3,'Float input: 24 V side isolated from the node'); figs.append(fig)
term(ax,(14,68),'TB2-1 24V+'); wire(ax,(14,68),(22,68))
term(ax,(22,68),''); label(ax,22,64.5,'TB3-1\nto float',ha='center',fontsize=8.5)
ax.add_patch(Rectangle((24,60),30,16,fill=False,lw=.8,ls='--',ec='#555')); label(ax,36,74.2,'FIELD',fontsize=8,fontweight='bold')
wire(ax,(22,68),(32,68)); wire(ax,(32,68),(39,70.5)); wire(ax,(41,68),(48,68)); ax.add_patch(Circle((32,68),.5,fc=INK)); ax.add_patch(Circle((41,68),.5,fc=INK))
label(ax,36,64.5,'S1  float switch\n(contact closes = 24V present)',ha='center',fontsize=8.5)
wire(ax,(41,68),(54,68)); term(ax,(54,68),''); label(ax,54,64.5,'TB3-2\nfrom float',ha='center',fontsize=8.5)
wire(ax,(54,68),(62,68)); wno(ax,18,70.2,'W11')
res(ax,66.5,68,False,'R3','6.8 kohm',L=7); wire(ax,(71,68),(74,68))
dot(ax,(74,68)); wire(ax,(74,68),(74,64)); wno(ax,76,70.5,'W12')
box(ax,78,38,24,32,'U2  PC817','opto-isolator')
pin(ax,(78,64),'1 A (LED+)','l'); pin(ax,(78,44),'2 K (LED-)','l'); pin(ax,(102,64),'4 C','r'); pin(ax,(102,44),'3 E','r')
wire(ax,(78,64),(74,64)); dot(ax,(74,64))
diode_v(ax,69,54,'D1','1N4148',up=True)
wire(ax,(69,57.2),(69,64)); wire(ax,(69,64),(74,64))
wire(ax,(69,50.8),(69,44)); wire(ax,(69,44),(78,44))
wire(ax,(69,44),(69,30)); wno(ax,66,40,'W13')
wire(ax,(14,30),(69,30)); term(ax,(14,30),'TB2-2 24V 0V'); dot(ax,(69,30))
label(ax,40,26.8,'24V 0V (converter negative). Not node GND.',ha='center',fontweight='bold')
# barrier
wire(ax,(90,36.5),(90,68),ls=(0,(5,3)),c='#a00'); label(ax,90,34.3,'isolation barrier',ha='center',fontsize=8.5,color='#a00')
label(ax,60,81.5,'24 V side',ha='center',fontweight='bold'); label(ax,115,81.5,'node side (battery 0V)',ha='center',fontweight='bold')
wire(ax,(102,44),(110,44),(110,30)); wno(ax,106,41.5,'W15'); dot(ax,(110,44)) if False else None
gnd(ax,(110,30)); label(ax,112,29,'node GND',fontsize=8.5,va='center')
wire(ax,(102,64),(112,64)); wire(ax,(112,64),(118,64)); wno(ax,104.5,61,'W14') if False else wno(ax,111,61,'W14')
dot(ax,(108,64)); wire(ax,(108,64),(108,67.5))
ax.add_patch(Rectangle((106.7,67.5),2.6,7,fill=True,fc='white',lw=LW,ec=INK,zorder=3))
wire(ax,(108,74.5),(108,78)); wire(ax,(106,78),(110,78))
label(ax,105.2,74.5,'R4',fontsize=FS,fontweight='bold',ha='right'); label(ax,105.2,72.3,'10 kohm',fontsize=FS,ha='right')
label(ax,108,79.6,'3V3 (TTGO 3V3 pin)',fontsize=8.5,ha='center'); wno(ax,111.8,72,'W16')
ax.add_patch(Rectangle((114,54),22,20,fill=False,lw=LW+.3,ec=INK)); label(ax,125,75.5,'TTGO',ha='center',fontweight='bold',fontsize=10)
ax.add_patch(Rectangle((114.5,62.8),7,2.4,fc='white',ec='none',zorder=4)); label(ax,115.2,64,'GPIO4',fontsize=8.5,va='center',zorder=6)
label(ax,125,60,'internal pull-up\nalso enabled',ha='center',fontsize=8)
ax.add_patch(Rectangle((8,12.5),124,12,fill=False,lw=.8,ls='--',ec='#555'))
label(ax,10,23,'NOTES',fontweight='bold')
label(ax,10,20.6,'1. LED current = (24 V - 1.2 V) / 6.8 kohm = about 3.4 mA. D1 only protects the LED if the float wires are reversed (cathode band toward pin 1).')
label(ax,10,18.2,'2. Float closed: LED on, GPIO4 pulled LOW, firmware reports "24V present". Open: GPIO4 HIGH via R4. A change wakes the node (ext0 on GPIO4).')
label(ax,10,15.8,'3. The 24 V converter negative and the battery negative stay separate. Only light crosses the PC817. Not a safety input; it reports 24 V, not tank level.')
# ---------- Sheet 4: GPS, GPS power switch and board
fig,ax=newsheet(4,'GPS module, GPS power switch and TTGO connections'); figs.append(fig)
box(ax,8,38,22,34,'GPS  NEO-6M')
label(ax,19,35.5,'GY-NEO6MV2 board, outside\nthe metal panel, antenna up',ha='center',fontsize=8,va='top')
pin(ax,(30,66),'VCC','r'); pin(ax,(30,50),'TX','r'); pin(ax,(30,42),'GND','r')
box(ax,44,56,14,18,'Q1  IRLML6402 (P-ch)','GPS power\nswitch',fs=9)
label(ax,45,66,'D',fontsize=8.5,va='center'); label(ax,57,70,'S',fontsize=8.5,va='center',ha='right'); label(ax,57,58,'G',fontsize=8.5,va='center',ha='right')
box(ax,90,25,40,52,'TTGO LoRa32 V2.1','ESP32 + SX1276')
for yy,n in [(70,'3V3'),(64,'5V'),(58,'GPIO25 (GPS power, LED)'),(50,'GPIO34 (input only)'),(42,'GPIO36'),(34,'GPIO4'),(28,'GND')]: pin(ax,(90,yy),n,'l')
# D to GPS VCC
wire(ax,(30,66),(44,66)); wno(ax,37,68,'W7'); label(ax,37,63.2,'VCC switched',ha='center',fontsize=8)
# 3V3 bus: Q1 source to TTGO 3V3
wire(ax,(58,70),(90,70)); dot(ax,(74,70)); wno(ax,83,72,'W16')
# R5 pull-up from bus down to gate node
wire(ax,(74,70),(74,68.5)); ax.add_patch(Rectangle((72.7,60.5),2.6,7,fill=True,fc='white',lw=LW,ec=INK,zorder=3)); wire(ax,(74,60.5),(74,59.5)); wire(ax,(74,59.5),(74,58))
label(ax,71.5,65.2,'R5',fontsize=FS,fontweight='bold',ha='right'); label(ax,71.5,63,'100 kohm',fontsize=8.5,ha='right')
# gate to GPIO25
wire(ax,(58,58),(90,58)); dot(ax,(74,58)); wno(ax,83,60,'W17')
# GPS TX to GPIO34
wire(ax,(30,50),(90,50)); wno(ax,60,52,'W6'); label(ax,60,47,'GPS TX',ha='center',fontsize=8)
# GPS GND to TTGO GND
wire(ax,(30,42),(36,42),(36,22),(84,22),(84,28),(90,28)); label(ax,60,23.2,'node 0V (sheet 1)',ha='center'); wno(ax,48,24.8,'W5')
# off-sheet stubs
wire(ax,(78,64),(90,64)); wno(ax,84,65.6,'W4'); label(ax,84,61.2,'+5V, sheet 1',ha='center',fontsize=8)
wire(ax,(78,42),(90,42)); wno(ax,84,43.6,'W9'); label(ax,84,39.2,'from sheet 2',ha='center',fontsize=8)
wire(ax,(78,34),(90,34)); wno(ax,84,35.6,'W14'); label(ax,84,31.2,'from sheet 3',ha='center',fontsize=8)
ax.add_patch(Rectangle((8,12.5),124,7,fill=False,lw=.8,ls='--',ec='#555'))
label(ax,10,17.4,'GPIO25 LOW turns Q1 on and powers the GPS only while a fix is taken (R5 keeps it off in deep sleep). GPS is powered from 3V3, GPS RX is not connected.')
label(ax,10,14.4,'Power the TTGO from the 5V pin. Check the 5V pin silkscreen on your board revision before connecting. GPIO25 also drives the onboard LED on the V2.1.')
# ---------- Sheet 5: wire list
fig,ax=newsheet(5,'Wire and terminal list'); figs.append(fig)
rows=[('W1','BAT+','TB1-1','F1','12V battery positive, straight from the battery'),
('W2','BAT+ fused','F1','U1 VIN+, D2 cathode','Also feeds the sense divider (W8)'),
('W3','BAT-','TB1-2','U1 VIN-, D2 anode','Battery negative = node 0V'),
('W4','+5V','U1 VOUT+','TTGO 5V','Buck output set to 5.0 V'),
('W5','node 0V','U1 VOUT-','TTGO GND, GPS GND, U2 pin 3','All one node ground'),
('W6','GPS TX','GPS TX','TTGO GPIO34','Input only pin'),
('W7','GPS VCC','Q1 drain','GPS VCC','Switched 3V3'),
('W8','BAT+ fused','F1 output','R1','Divider top'),
('W9','SENSE','R1/R2/C1 node','TTGO GPIO36','2.65 V at 14.7 V'),
('W10','node 0V','R2, C1','node 0V','Divider bottom'),
('W11','24V+','TB2-1','TB3-1','From the 12-24V converter output'),
('W12','FLOAT','TB3-2','R3, D1 cathode, U2 pin 1','Through 6.8 kohm'),
('W13','24V 0V','U2 pin 2, D1 anode','TB2-2','Converter negative. NOT node GND'),
('W14','FLOAT SIG','U2 pin 4 (C)','TTGO GPIO4, R4','LOW = 24V present'),
('W15','node 0V','U2 pin 3 (E)','node 0V','Logic side ground'),
('W16','3V3','TTGO 3V3','Q1 source, R4, R5','Pull-ups and GPS supply'),
('W17','GPS PWR','TTGO GPIO25','Q1 gate, R5','LOW = GPS on')]
cols=[8,22,44,76,108]; hdr=['Wire','Net','From','To','Notes']
y=80
for x,h in zip(cols,hdr): ax.text(x,y,h,fontsize=10,fontweight='bold')
ax.plot([6,134],[y-1.2,y-1.2],color=INK,lw=1.2)
for i,r in enumerate(rows):
    yy=y-4-i*3.1
    if i%2==0: ax.add_patch(Rectangle((6,yy-1.4),128,2.9,fc='#f2f2f2',ec='none'))
    for x,t in zip(cols,r): ax.text(x,yy,t,fontsize=8.5,va='center')
yy=y-4-len(rows)*3.1-1
ax.text(8,yy,'Terminals: TB1 = 12V battery in (1 = BAT+, 2 = BAT-).  TB2 = 24V from the converter for the float circuit (1 = 24V+, 2 = 24V 0V).  TB3 = float contact (1 = to float, 2 = from float).',fontsize=8)
ax.text(8,yy-2.8,'Parts: F1 1A fuse + holder, U1 LM2596, U2 PC817, D1 1N4148, D2 SMBJ18A, Q1 IRLML6402, R1 100k, R2 22k, R3 6.8k, R4 10k, R5 100k, C1 100nF, NEO-6M, TTGO LoRa32 V2.1, 3 x 2-pos terminal blocks.',fontsize=8)
import os
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'field-node-schematic.pdf')
with PdfPages(OUT, metadata={'Title': 'LoRaWAN field node schematic', 'Author': '', 'Creator': 'generate_schematic.py'}) as pp:
    for f in figs: pp.savefig(f)
print('ok')
