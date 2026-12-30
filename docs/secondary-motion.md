# Secondary motion prototype

This experiment is archived on `archive/jiggle-physics` in both
[Licornus](https://github.com/reicrof/licornus/tree/archive/jiggle-physics) and
[Fieldwork](https://github.com/reicrof/fieldwork/tree/archive/jiggle-physics).
Use those two branches together. Each preserves the starting integration state
in a separate commit before the prototype changes.

The active demo has been restored to the native female character from before
the medium torso transplant, including its matching size surfaces, rig and cage
profile. The complete-medium and torso-graft assets remain as inactive experiments.
Female size edits retain the model buffers; head, hair and accessories keep their
authored shape.

Build the sibling prototype Fieldwork SDK, then run:

```sh
python3 build.py --release --sdk ../Fieldwork/zig-out/engine
build/linux-x64-release/app/licornus --secondary-demo
```

The left character uses animation alone. The right character adds the Fieldwork
secondary solver to the same motion. Both use the shared casual wardrobe. Tab
switches the female and male fits. **B**, or the method button at the top right,
switches the right character between **Deformation cage** (default) and the
**Original helpers**. Both simulations advance together, so comparison retains
the exact animation time, size, gravity and side-to-side settings, including
while paused. The left character always shows animation alone.

The original female preset uses two tetrahedral clusters; the original male
preset uses a short chain and paired suspended points. The female garment now
conforms to the user-supplied `med.glb` and `large.glb` reference surfaces. The
30% target reduces the medium reference in width, height and depth; 60% uses its
T-shirt chest contour. The 100% target combines that continuous torso with the
larger reference's rounded cup contour. Both comparison characters use the same
three morphed targets. The male garment is unchanged.

| Key | Action |
| --- | --- |
| Tab | Switch body fit |
| B / Method button | Compare deformation cage and original helpers |
| Size slider | Female 30–100%, with targets at 30/60/100; male 60–150% |
| Gravity slider | Adjust extra downward pull from 0% to 1000% |
| Side-to-side slider | Adjust lateral response from 0% to 200% |
| Left / right arrow | Adjust the last selected slider in 5% steps |
| 100% button / Home | Reset that slider / the last selected slider |
| 1 / 2 / 3 / 4 | Run / jump and land / turn / settle |
| 5 | Standing side-to-side comparison |
| Space | Jump immediately |
| F | Cycle exaggerated, supported and rigid |
| S | Toggle slow motion |
| P | Pause |
| G | Toggle the added motion |
| D | Show particles and animated targets; cage edges and pinned points in cage mode |
| C | Toggle close-up framing that follows the jump |
| R | Reset |
| Drag / right drag / wheel | Orbit / pan / zoom |
| Esc | Close |

Each fit remembers its own size for the current session. The slider resizes both
comparison characters together, including their helper targets, constraint rest
lengths/volumes and travel bounds. It updates while paused without advancing the
animation; the secondary state resets on a size edit to prevent a false impulse.
Dragging the slider captures the pointer, so it cannot orbit the camera. Mouse
wheel over the slider also adjusts size. The authored mesh files are not changed
by these preview controls.

Gravity and side-to-side also have separate values for each fit. Their 100%
positions preserve the current preset. Gravity multiplies the same 4 m/s²
cosmetic acceleration at every size: 0% removes it, 200% doubles it and 1000%
multiplies it by ten. Side-to-side scales
lateral compliance and travel; 0% locks that axis and higher values loosen the
response. The resulting motion depends on the movement and support preset.
Tuning applies on the fixed tick without restarting animation or rebuilding
geometry. Paused edits are retained and take effect as simulation resumes.
Switching support presets keeps the slider values.

All three controls capture pointer drags and support mouse-wheel adjustment.
Click a slider to select it for arrow keys and Home; its label highlights. Each
100% button resets only its own control. Wide windows place the controls beside
the comparison and shift the camera framing to keep both models visible.
The breast size slider blends the three complete chest targets. The 45% and
80% samples lie halfway between the primary targets. `secondary_reference.py`
reads the supplied meshes in background Blender, straightens the posed larger
torso and samples the garment surfaces. It averages the medium model's two
sides, smooths high-frequency fabric detail, and retains the clean outside half
of one large cup. That half is mirrored within each host cup and across the
chest; a smooth garment bridge joins them. The original GLBs are read only.

The baked atlas records source hashes and registration axes. Authoring conforms
vertices radially around the host torso, changing circumference as well as
forward depth. It preserves the full upper-chest and underbust surfaces instead
of adding a bulge to the old chest. The source topology, UVs and rig remain in
place. All targets use the original mesh's winding when recomputing normals,
including 100%; comparing newly bent faces to old normals caused false creases.
Chest skin ownership fades into the shoulder and waist weights. The male model
retains its existing localized growth field and assets.

This follows the authored-morph workflow described by
[Virtual Society's character artist](https://virtualsociety.co/en/devblog/post/personnage-vs-modelisation)
and [Unity's blend-shape documentation](https://docs.unity.com/en-us/engine/6000.3/manual/assets-and-media/asset-types/mesh/get-started-with-meshes/anatomyofa/data-deformable-meshes).
[BodySlide's outfit-conforming discussion](https://github.com/ousnius/BodySlide-and-Outfit-Studio/issues/93)
describes transferring reference-body morphs to clothing.
[Character Creator's morph list](https://www.reallusion.com/contentstore/iclone/pack/cc_essential_morph_skin/morph-sliders.aspx)
separates size, diameter and proximity. These sources inform the workflow;
the endpoint profiles here are authored for this prototype's own clothed mesh.

`src/secondary_shape.c` blends the sparse, topology-matched vertex targets.
The new female `SSZ2` stream explicitly marks direct morphs. Female skinning
stays at unit scale; only the independent physics proxy is resized. This avoids
combining a small target with compensating bone scaling, which distorted the
chest where weights crossed between skeleton branches. The male `SSZ1` stream
retains its existing weighted-scale correction. Both formats validate their
headers, keys, attributes and checksums against the `.part` mesh.

Geometry is replaced only on a size edit; both comparisons publish together
without advancing animation. Ordinary frames do not rebuild meshes. Arm contact
is still not part of this cosmetic prototype; underarm folds remain visible in
some running poses.

## Deformation cage

Each breast has a fitted 2 × 2 × 3 cage: a broad fixed root ring, a middle
ring and a narrower front ring, for 24 particles total. The male region also
uses 2 × 2 × 3 points: two connected cells along the pelvis-base-to-tip axis,
projecting outward with a slight downward angle. Its three four-point
cross-sections are perpendicular to that axis; only the base ring is fixed.
Female rings refit to the actual morphed garment at each size, using the target
footprint for width and height. The male cage retains its existing growth map.
Bindings are rebuilt only on size changes. Neighboring
tetrahedra share points and edge constraints. Volume constraints retain fullness,
while softer shear links allow sag, compression and swing. The male cross-section
links permit enough narrowing for downward stretch. Exposed controls collide
with the existing torso/thigh capsules. Both free male cross-sections can
contact the thighs.

Gravity accelerates every free cage point, including the middle ring; the body
attachment ring is pinned. Mesh vertices follow their fixed cage bindings.
Breast mass is distributed over the middle/end rings in a 1.6:2.2 ratio, retaining
the same total mass with an end only 1.375 times heavier. Softer base-to-middle
links and firmer middle-to-end coupling let the whole volume sag. Every free middle point receives gravity; the end retains greater mass.
The shallow minimum-size cage has stronger coupling between its free rings. The male end remains 3 times heavier than its middle.
Goal stiffness uses a fixed reference mass so extra mass does not also stiffen
the goal spring. D draws the cell outlines: amber roots, teal middle
points and purple heavy ends. The outline includes the global surface strain
limit, showing the displacement field applied to the mesh at extreme gravity.
Local attachment fades can further reduce individual vertices. Internal
tetrahedral braces remain hidden.

The cage is independent of the 64-joint render skeleton. Fieldwork's generic
`fw_cage_bind` finds material coordinates in the actual fitted neutral lattice;
`fw_cage_sample_bound` evaluates its displacement and derivatives. Licornus binds
the size-corrected neutral garment once at load/resize and retains those weights
through animation. Vertices therefore keep their attachment rather than being
remapped through a rectangular field every frame. Support envelopes follow the current breast footprints, blending into the
ribcage. This keeps the small cage from pulling on unrelated shoulder vertices.
The male envelope fades motion into the torso/thighs. Their derivatives are included in the
deformation gradient; pre-sculpt helper weights no longer pinch the lower cup
or suppress its landing motion.
Limited extrapolation covers rounded surfaces just outside the coarse lattice;
the headless report includes the influence-weighted neutral binding residual.

Licornus maps the displacement back through the blended skin transform before
upload and transforms normals using the deformation gradient. The original
helper swing is disabled in cage mode, avoiding double deformation.

Smooth rear/upper attachment envelopes and a bounded displacement gradient
protect the rounded surface at high gravity. A local triangle guard further
reduces displacement around narrow shoulder/thigh attachment triangles and shares
that reduction across duplicated seams. It solves the current field afresh each
tick, close to the safe boundary, so unequal old limits cannot create a new
crease or suppress the entire cup when a bounce reverses. A
conservative fallback reduces the surface response if local constraints conflict.
Consequently, extreme gravity can reach the shape protection limit instead of
stretching the surface indefinitely. The cage remains a cosmetic approximation.

Only the two deforming actors retain CPU surface data. Both cages keep simulating;
only the visible fit evaluates its surface guard and uploads vertices. The renderer updates a
cycled private vertex stream; ordinary ticks do not re-import a GLB or rebuild
materials. Color and shadow passes use the same stream. This CPU prototype is
intended for visual tuning; the deformable renderer API currently has no surface
picking and conservatively skips culling for an actively deformed piece.

The original helper rig's exaggerated preset deliberately makes the response easy to see: lower
stiffness and damping, with up to 11 cm vertical particle travel.
The male preset has a 1.84 Hz sideways spring, lower damping and 13 cm lateral
travel at 100% size. Standing side-to-side motion makes the lag easy to compare
without the running legs obscuring the cloth. Both characters receive the same
root motion; the bulge follows through inertia. In the 480-tick checks, sampled
cloth points reach about 5.1 cm sideways in this mode and 8.7 cm during running.
Internal distance and volume constraints keep the clusters coherent while they swing;
The original female helper solver applies weighted translations. Rotating its
100% bind pivots after a direct mesh shrink could reverse small-size gravity
response, so swing is disabled for those morphs. The male rig retains helper
rotation limited to about 43 degrees. The upright jump is 52 cm high and lasts 0.72 seconds,
then leaves time to see the landing oscillations settle. Close-up framing is
enabled initially. These are art-tuning starting points, not calibrated tissue
simulation. The sculpted garment already
has a gravity-shaped rest pose, so the demo uses reduced additional gravity.
Size now changes mass rather than gravitational acceleration. Nominal mass scales
with `size³`: 2.7%, 21.6% and 100% at the three female targets; the male
range extends to 337.5% mass at 150% size. The 100% gravity setting stays at
4 m/s². Elastic stiffness scales with linear size and volume compliance with
`size³`, retaining the accepted 100% response while letting larger regions carry
more weight. This applies to both the cage and original helper methods. Surface
shape protection still bounds deliberately extreme settings.
Only the dedicated demo advances secondary motion; normal games retain their
existing animation behavior. Clothing support is a preset here, not cloth
simulation. Helpers are excluded from the rigid ragdoll.

`tools/secondary_rig.py` adds named leaf helpers to the shared skeleton and
assigns localized weights on the casual garments. `tools/secondary_mesh.py`
refines only the chest/pelvis patches, splits shared edges together across UV
seams, and refreshes smooth normals after reshaping. A small existing opening in
the male trouser fly receives a cloth backing so it cannot gape during motion.
Run the rig generator after the normal asset
export. It refuses to process an already augmented rig. Use `--source` with an
unmodified export to regenerate deterministically. The isolated worktree retains
the original three assets in `build/secondary-baseline`.

Regenerate the current comparison assets with:

```sh
python3 tools/secondary_rig.py --source build/secondary-baseline --pelvis-scale 1 --detail 3 --cage-morph-header src/secondary_breast_morphs.inc
```

Target registration and cage footprints live in
`tools/secondary_breast_morphs.json`. The compact sampled donor surfaces live in
`tools/secondary_chest_reference.json`; normal builds need only the generated
character assets. To refresh the atlas from the supplied local references:

```sh
blender -b --python tools/secondary_reference.py -- --medium /path/to/med.glb --large /path/to/large.glb
```

Then run the rig generator above and rebuild. `tools/secondary_morphs.py` fits
and blends the targets; `src/secondary_breast_morphs.inc` supplies the matching
cage footprints. Runtime slider evaluation blends baked positions and normals.
It does not run Blender or sample the reference meshes.

`--fit 1` rebuilds only the female garment. `--pelvis-scale 0` restores the
original male profile. The legacy `--breast-scale` option no longer controls
the rebuilt female targets. `--detail 0` disables local
refinement; 3 allows up to three passes, stopping at the requested local edge
length. The generated female body has 22,944 vertices / 40,493 triangles, and the
male body 21,856 / 38,555, versus 16,795 / 28,846 originally. Moving-surface median
edge lengths are roughly 10 mm and 7 mm respectively. The rest of each body keeps
its original resolution, and the skeleton still uses the same 13 helpers within
the 64-joint snapshot budget. These shared asset edits are confined to the
prototype worktree. Refinement improves deformation detail; this remains a small
cosmetic proxy rig, not full tissue or cloth simulation.

Headless integration check:

```sh
FW_TEST_OFFSCREEN=1 build/linux-x64-release/app/licornus --secondary-test
```

For an offscreen render use `FW_TEST_OFFSCREEN=1`, `LC_SECONDARY_TICKS=180`, and
`--secondary-demo`. Optional `LC_SECONDARY_CAPTURE=/absolute/folder` writes RGBA
frames at 30 fps. `LC_SECONDARY_BODY=1` selects the male fit;
`LC_SECONDARY_MODE=0..4` selects a motion (4 is standing sway); `LC_SECONDARY_WARMUP=120` advances the
simulation before capturing. `LC_SECONDARY_CLOSE=0` starts in full-body framing. `LC_SECONDARY_YAW` sets the
initial orbit angle in radians for offscreen axis inspection.
`LC_SECONDARY_REST=1` uses the neutral pose for offscreen geometry review.
`LC_SECONDARY_FEMALE_SIZE` and `LC_SECONDARY_MALE_SIZE` set initial relative sizes
from 0.3 to 1.0 and 0.6 to 1.5 respectively (default 1). The headless check exercises the same pointer/key
handlers at different UI scales, including drag capture, bounds, body switching,
paused resizing and reset.
`LC_SECONDARY_FEMALE_GRAVITY` / `LC_SECONDARY_MALE_GRAVITY` and
`LC_SECONDARY_FEMALE_SIDE` / `LC_SECONDARY_MALE_SIDE` set initial tuning values
from 0 to 10 for gravity and 0 to 2 for side-to-side (default 1). The reference checks cover both endpoints, independent
fit values, all slider/reset hit regions, scaled input, wheel/keyboard controls,
and retaining tuning through pause and support changes.
The 1000% gravity checks include each model at its maximum size while settling,
jumping and swaying, with side-to-side set to 200%.
`LC_SECONDARY_CAGE=0` selects the original method; 1 selects the cage (default).
`LC_SECONDARY_VALIDATE=1` checks the actual cage-deformed surface, normals,
triangle orientation/area and skin-space mapping. It also compares resized
animated core surface areas with the accepted 100% surface in the same pose.
Articulated attachment blends are excluded from that area comparison because
arm/leg/spine motion can compress them independently of resizing. `LC_SECONDARY_TOGGLE_SWEEP=1`
switches methods every 30 ticks in a bounded run, exercising stream restoration.
The reference suite checks the outward male axis, gravity across every breast
middle point, pinned roots, fitted binding, visible landing follow-through, both methods, all five motions, independent tuning,
size extremes, zero/max gravity and lateral response, and live size changes.

`LC_SECONDARY_SIZE_SWEEP=1` with a bounded tick count exercises the active
fit's entire range and back over 240 ticks. Use it offscreen; it also exercises
GPU geometry replacement and animation rebinding. `tests/secondary_shapes.c`
checks all 71 female and 91 male integer percentages for folded/collapsed faces,
finite unit normals, unchanged skin/UV/index data and repeatable resets. Female
checks cover radial conformance, fixed collar/waist/back attachments, bounded
projection, increasing width and fullness, outward winding, triangle area
relative to the enclosing target pair, continuous interpolation and unit-scale
skin frames. A regression check verifies that 100% normals match the base mesh. Male keys still match the runtime growth map. Integration checks
verify cage fitting, increasing settled weight, visible landing follow-through,
cubic nominal mass and size-independent gravity. Captures are silent; keep
all automated runs offscreen.

Run the focused reference checks without launching arcade games:

```sh
FIELDWORK_SDK=../Fieldwork/zig-out/engine python3 tests/run.py --secondary-only
```

## Historical timings: complete-medium experiment

These measurements and line counts describe the complete-medium experiment
before restoring the native character. They are retained for comparison, not
as measurements of the restored model. The opt-in profiler remains available.

The reusable Fieldwork implementation is 621 C file lines (274 solver, 135 pose
integration, 212 cage interpolation), plus 152 header lines. Licornus adds 725
lines for cage fitting/deformation/fold protection and 224 for size sampling.
The separate 1,635-line demo includes UI, loading, comparisons, validation and
opt-in timing. These are physical file lines including comments and blanks;
asset-generation scripts and generated data are excluded.

Measured on an AMD Ryzen 5 3600X, release build, default 100% size/gravity/side
settings, jumping and landing. Headless measurements excluded validation and
used the final 512 samples of a 600-tick run after skipping 30 startup ticks:

| CPU work per simulated character | Female median / p95 | Male median / p95 |
| --- | ---: | ---: |
| Particle constraint solver | 0.102 / 0.116 ms | 0.053 / 0.061 ms |
| Surface mapping and fold guard | 2.520 / 3.915 ms | 1.632 / 1.991 ms |

The female model has 24 cage points and 38,282 render vertices; the male has
12 cage points and 21,856 body vertices. Both use 6 substeps and 8 iterations.
The current guard scans the whole mesh, so its cost is much larger than the
small particle simulation. Restricting that work to affected vertices/faces is
the first production optimization to investigate.

An additional 150-frame offscreen run used **llvmpipe software Vulkan**, not a
hardware GPU. Female CPU medians were 0.116 ms solver, 4.646 ms guard and 2.803 ms
for the combined deformation/transfer-buffer fill/upload-command submission
(120 samples; p95 0.144 / 7.820 / 4.248 ms). Software rendering competes for CPU
time, so these numbers should not be combined with the headless measurements.
The upload timer does not measure GPU completion, total frame time, animation
cost, or hardware-GPU rendering cost. Female slider edits retain materials and
textures; size sampling and cage rebinding are timed separately when exercised.

Enable measurements only when needed:

```sh
FW_TEST_OFFSCREEN=1 SDL_AUDIO_DRIVER=dummy LC_SECONDARY_PROFILE=1 \
LC_SECONDARY_TICKS=600 build/linux-x64-release/app/licornus --secondary-test
```

Use `--secondary-demo` with `FW_TEST_OFFSCREEN=1` to include the renderer's
deformation/upload-submission timing. Avoid captures, validation, and concurrent
tests while measuring. `LC_SECONDARY_SIZE_SWEEP=1` additionally reports size
rebind cost. The timings print when the bounded run ends.
