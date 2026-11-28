# First-person equipment art

Zero Hour draws these cosmetic models while controlling infantry in first person.
The rifle sights, hand poses and field terminal use original or openly licensed game art.
The models use native unit weapons and abilities.

| Game model | Equipment | Art source |
| --- | --- | --- |
| FPRifle | Ranger carbine | M4A1 by 3DModelsCC0 |
| FPAKRifle | Rebel and Red Guard rifle | AK-47 by 3DModelsCC0 |
| FPGunner | Burton's support weapon | Heavy-barrel carbine and Suomi drum variant by FPS Mode, from the 3DModelsCC0 pack |
| FPSniper | Jarmen Kell's scoped rifle | Bolt Action Rifle 7.62 by Mateusz Sadek for Poly Haven |
| FPLaptop | Black Lotus and Hacker field terminal | Laptop, open v1 directed by mattashes for Prop Commons |

## Credits

The firearm meshes and textures come from the CC0 assets listed in FPS Mode's per-weapon manifest.
The four upstream model IDs are `ar_a4`, `ar_k47`, `lmg_l56` and `sniper_s90`.
[GitHub models](https://github.com/kter1/fps-mode-public/tree/6a1fec0a0173cb9a6592bf7957b3aa23f256738c/content/models/weapons) · [Per-weapon credits](https://github.com/kter1/fps-mode-public/blob/6a1fec0a0173cb9a6592bf7957b3aa23f256738c/content/manifest/weapons.json) · [3DModelsCC0 pack](https://3dmodelscc0.itch.io/free-cc0-guns-explosives-pack) · [Poly Haven rifle](https://polyhaven.com/a/bolt_action_rifle_7_62)

The gloves and sleeves use para's CC0 FPS arms, based on MakeHuman geometry and adapted by Zee Dot Weapons.
GeneralsX fitted separate finger and knuckle guards, painted the glove and sleeve textures, and posed both hands for each piece of equipment.
[GitHub arm and license](https://github.com/zees-games/zee-dot-weapons/tree/902619ee44d996d138c656f6f1d6168a2bb2cadd/assets/arms) · [Original arms](https://opengameart.org/content/fps-arms-rigged-only)

Mattashes directed the original open laptop, published under CC0 with AI assistance.
GeneralsX adapted the case, protective corners, keyboard and display.
The green display artwork is a static texture.
[GitHub model and metadata](https://github.com/Propcommons/propcommons/tree/cf4236d9c97ea38f77288f3a8c939e0ad882d77b/assets/mattashes/laptop/v1) · [Original model preview](https://propcommons.github.io/propcommons/assets/mattashes/laptop/v1/) · [CC0 license text](CC0-1.0.txt)

## Editing

The source folder contains self-contained glTF models, including posed hands and embedded textures.
Open [FieldGlove.blend](source/FieldGlove.blend) in Blender to edit the glove panels, wrist closure and packed textures.
The [glove fitting script](../../scripts/tooling/fit_first_person_gloves.py) transfers that artwork to posed meshes with the original arm rig's vertex order.
GeneralsXFirstPerson.big contains the W3D models, mipmapped DDS textures and asset credits.
The build installs the archive alongside the Zero Hour executable.

To rebuild the archive, install ImageMagick and run the following commands from the repository root with Blender 5.3.
The conversion uses the OpenSAGE exporter from the supplied checkout for this invocation.

```sh
git clone --recurse-submodules https://github.com/OpenSAGE/OpenSAGE.BlenderPlugin.git build/first-person-exporter
git -C build/first-person-exporter checkout 53d77d38bb39b6aa2414ebfe092fc2a1c3cee1db
git -C build/first-person-exporter submodule update --init
blender -b --factory-startup --disable-autoexec --python-exit-code 1 \
  --python scripts/tooling/build_first_person_art.py -- build/first-person-exporter
```
