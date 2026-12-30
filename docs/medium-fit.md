# Complete medium character fit (inactive experiment)

`assets/characters/medium-fit.glb` starts from the complete supplied `med.glb`.
Select **medium-fit** under Models in Model Studio. It retains the source face,
hair, hands, clothing and textures, resized toward the original female's head,
arm span, limb thickness and standing height. It uses the shared humanoid rig.
The jiggle demo now uses the restored native female model from before the
torso transplant. This complete-medium candidate remains available in Model
Studio; its experimental size streams are no longer loaded by the jiggle demo.

| Measurement | Original female | Fitted medium |
| --- | ---: | ---: |
| Triangles, including head and hair | 37,840 | 37,835 |
| Exported vertices | 21,395 | 38,282 |
| Standing height | 1.741 m | 1.742 m |
| Hand-to-hand span | 1.578 m | 1.568 m |

The supplied model had 498,206 triangles. The reduction preserves its UVs;
those texture seams still require more exported vertices than the original.
This is a proportion and topology prototype using decimation and transferred
skin weights, not manually authored animation topology. Idle, walk and run
bindings were checked with the runtime decoder, and sampled poses were
rendered offscreen. The experimental integration blended breast targets at 30%, 60% and
100%; 100% preserves the fitted source geometry. The cage follows the current
surface at every size, and the original helper method remains available with B.
The donor fingers retain their relaxed
source pose on the hand joints; full finger articulation needs a separate fit.

Regenerate from the Licornus checkout with Blender 4.0:

```sh
blender -b -t 4 --python-exit-code 1 --python tools/medium_fit.py -- \
  --source /home/charles/Documents/model/med.glb \
  --reference build/secondary-baseline/body0_1.part \
  --out assets/characters/medium-fit.glb \
  --blend ../medium-fit.blend
python3 tools/medium_secondary.py
```

The reference is the original female body saved before the secondary-motion
experiments, combined with `head1.part` and `hair21.part`. The adjacent
`medium-fit.json` records source and rig hashes, counts, bounds and fitting
parameters. The optional Blend file contains the fitted geometry and materials;
the exported GLB contains the shared rig and skin weights. Embedded textures
are converted to PNG for Fieldwork without changing their decoded pixels.
The authoring scripts require Pillow; `medium_fit.py` also requires Blender.

`medium_secondary.py` prepares `medium-fit.part`, `medium-fit.sizes` and
`src/secondary_medium_profile.inc`. These files are retained for the inactive complete-model experiment.
They do not replace the active native character or its cage profile.

Build with `python3 build.py --release --sdk ../Fieldwork/zig-out/engine` to
include the new character in the packaged Model Studio library.

Before the restoration, validation of the complete-medium integration covered all integer size percentages,
animation, original/cage methods, independent tuning and gravity extremes.
The complete model was also captured offscreen at 30%, 60% and 100%, and a
240-tick rendered sweep passed while resizing and switching methods. The
renderer checks validated the selected fit's evaluated surface; headless checks
evaluated both fits. See [prototype timings](secondary-motion.md#prototype-cost)
for the measured CPU cost and the software-renderer limitation.
