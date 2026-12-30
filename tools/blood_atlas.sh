#!/bin/sh
# Pack the GameJam grayscale coverage maps into a straight-alpha 2x2 effect sheet.
set -eu
dir="$1/Assets/Vefects/Free Blood VFX/VFX/Textures"
mkdir -p assets/effects
ffmpeg -v error -nostdin -y \
    -i "$dir/T_VFX_Splat_Radial_01.TGA" \
    -i "$dir/T_VFX_Splat_Radial_02.TGA" \
    -i "$dir/T_VFX_Splat_Directional_02.TGA" \
    -filter_complex "
    [0:v]scale=256:256,format=gbrap,split=2[wet][edge];
    [wet]geq=r='110+0.23*r(X,Y)':g=7:b=16:a='min(255,5*r(X,Y)+max(0,1800-26*hypot(X-128,Y-128)))'[pool];
    [1:v]scale=256:256,format=gbrap,geq=r=164:g=8:b=22:a='min(255,5*r(X,Y))'[impact];
    [2:v]scale=256:256,format=gbrap,geq=r=140:g=5:b=14:a='min(255,6*r(X,Y))'[drops];
    [edge]geq=r='95+0.35*r(X,Y)':g=3:b=11:a='min(255,5*r(X,Y)+max(0,2100-30*hypot(X-128,Y-128)))'[cut];
    [pool][impact][drops][cut]xstack=inputs=4:layout=0_0|256_0|0_256|256_256,format=rgba" \
    -frames:v 1 assets/effects/blood.png
