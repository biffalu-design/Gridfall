# Models (FBX source files)

Drop exported models here and push them. `Update.bat` imports anything new or
changed into Unreal (`Tools/ImportModels.py`), so nobody has to commit Unreal
`.uasset` files for models. FBX files are stored with Git LFS.

## Layout

```
Models/
  Enforcer/
    Enforcer.fbx        the model itself (rigged for units, plain mesh is fine for buildings)
    Idle.fbx            every other FBX is an animation for the same skeleton
    Walk.fbx
    Attack.fbx
    Ability.fbx
    Death.fbx
```

- The folder name is the model's name. The model FBX must be named the same as
  the folder (or `Mesh.fbx`).
- Animation FBX names are up to you; the file name becomes the animation's name.
- Export from Meshy as **FBX**, with animations as separate files if possible.

## Where they end up in Unreal

- Model: `/Game/Gridfall/Models/<Name>/<Name>`
- Animations: `/Game/Gridfall/Models/<Name>/Anims/<FileName>`

That folder is rebuilt from these FBX files on each PC, so it is not in Git.

## Using a model in the game

Add a row to `Data/Models.csv` (see `Data/README.md`), for example:

```
Enforcer,Gridfall/Models/Enforcer/Enforcer,Gridfall/Models/Enforcer/Anims/Idle,Gridfall/Models/Enforcer/Anims/Walk,...
```
