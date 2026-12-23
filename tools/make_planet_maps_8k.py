import sys
from PIL import Image
S,O=sys.argv[1]+'/','assets/planets/'
for a,b,m,q in (('8k_earth_daymap.jpg','earth8k_day.jpg','RGB',92),('8k_earth_nightmap.jpg','earth8k_night.jpg','RGB',88),('8k_earth_clouds.jpg','earth8k_clouds.jpg','L',82),('8k_moon.jpg','moon8k.jpg','L',80),('8k_mars.jpg','mars8k.jpg','RGB',92)):
    im=Image.open(S+a).convert(m); assert im.size==(8192,4096); im.save(O+b,quality=q,subsampling=0)
r=Image.open(S+'8k_saturn_ring_alpha.png').convert('RGBA'); r.resize((4096,4),Image.BOX).save(O+'saturn_ring4k.png')
