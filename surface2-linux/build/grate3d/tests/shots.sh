#!/bin/sh
# shots.sh <scene>... : run glmark2-es2 scenes on the tablet with the grate driver, screenshot each, build a contact sheet in $OUT
S="-i $HOME/.ssh/id_surface -o BatchMode=yes -o ConnectTimeout=8 -o ServerAliveInterval=15"
OUT=${OUT:-/home/user/.claude/jobs/ccfc480c/tmp}
ssh $S surface@surface2.lan ". /opt/grate/env; export DISPLAY=:0; cd /tmp; rm -rf shots; mkdir shots; i=0; for b in $*; do i=\$((i+1)); (timeout 20 glmark2-es2 -s 640x400 -b \$b:duration=5 >/dev/null 2>&1 &) ; sleep 4.5; scrot -o /tmp/shots/\$(printf %02d \$i).png; sleep 3; done; cd shots && tar cf /tmp/shots.tar *.png"
scp -q $S surface@surface2.lan:/tmp/shots.tar $OUT/ && cd $OUT && rm -rf shots && mkdir -p shots && tar xf shots.tar -C shots && python3 - <<'PY'
from PIL import Image
import glob
fs=sorted(glob.glob('shots/*.png'))
tw,th=480,320
cols=4; rows=(len(fs)+cols-1)//cols
sheet=Image.new('RGB',(tw*cols,th*rows))
for k,f in enumerate(fs):
    im=Image.open(f).convert('RGB').crop((600,300,1320,780)).resize((tw,th))
    sheet.paste(im,((k%cols)*tw,(k//cols)*th))
sheet.save('sheet.png')
PY
