# Horizon Forbidden West Mods

Native plug-ins for Horizon Forbidden West Complete Edition on Steam 1.5.80.0.
Each mod has its own installation and configuration instructions.

| Mod | Instructions |
| --- | --- |
| Better Crafting | [Crafting and configuration](mods/BetterCrafting/README.txt) |
| Climbing Assist | [README](mods/ClimbingAssist/README.txt) |
| Extended Focus | [README](mods/ExtendedFocus/README.txt) |
| Faster Mounts (playtest) | [Mount speeds and Gauntlet Runs](mods/FasterMounts/README.txt) |
| Fluid Melee Combat (playtest) | [Controls, presets and testing](mods/FluidMeleeCombat/README.txt) |
| Ghost Progression | [Skills and installation](mods/GhostProgression/README.txt) |
| Outfit and Valor Surge Wheel | [Controls and configuration](mods/OutfitWheel/README.txt) |
| Recover Detached Machine Parts | [README](mods/RecoverDetachedMachineParts/README.txt) |
| Second Weapon Wheel | [Controls and Inventory setup](mods/SecondWeaponWheel/README.txt) |
| Shieldwing Glide (playtest) | [Glider settings](mods/ShieldwingGlide/README.txt) |
| Smart Stash Restock | [README](mods/SmartStashRestock/README.txt) |
| Untimed Challenges | [Arena, Hunting Grounds and Melee Pit settings](native/package/README.txt) and [legacy Arena installer](native/standalone-readme.txt) |
| Untimed Hunting Ground Stripes | [README](mods/UntimedHuntingGrounds/README.txt) |
| Upgrade Shopping List | [README](mods/UpgradeShoppingList/README.txt) |
| Weapon Techniques per Ammo Type | [README](mods/WeaponTechniquesPerAmmoType/README.txt) |
| Increased Weapon Ranges | [Installation and full INI reference](mods/SharpshotRange/README.txt) |

## Build on Windows

Install Python 3.10 or later and Zig 0.14.1 for Windows x64. Use the upstream
MinHook v1.3.4 source ZIP. The build checks its SHA-256.

```powershell
python mods/package.py "C:\path\to\zig.exe" "C:\path\to\minhook-v1.3.4.zip"
python native/package.py "C:\path\to\zig.exe"
python mods/tests/packages.py
```

The build writes Vortex archives to `mods/release` and `mods/playtest`.
Pass `--only SharpshotRange` to build just Increased Weapon Ranges. The package test
checks archive integrity, installer metadata, and the Native Loader callback
in a separate Windows process.

To also build the standalone Arena installer, pass `--standalone-csc` with
the .NET SDK's Roslyn `csc.dll` and `--framework-refs` with the .NET
Framework reference assembly directory to `native/package.py`.

## Credits

- [MinHook v1.3.4](https://github.com/TsudaKageyu/minhook/releases/tag/v1.3.4) by Tsuda Kageyu and contributors · [License](https://github.com/TsudaKageyu/minhook/blob/v1.3.4/LICENSE.txt)
- [Odradek](https://github.com/ShadelessFox/odradek) by ShadelessFox and contributors

The following mods use MinHook and include `MinHook-LICENSE.txt` in their ZIPs.

- Better Crafting
- Climbing Assist
- Extended Focus
- Fluid Melee Combat
- Ghost Progression
- Increased Weapon Ranges
- Outfit and Valor Surge Wheel
- Second Weapon Wheel
- Recover Detached Machine Parts
- Smart Stash Restock
- Upgrade Shopping List
- Weapon Techniques per Ammo Type
