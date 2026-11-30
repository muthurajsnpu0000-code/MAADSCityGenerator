param([string]$SpecPath)
$SpecPath = (Resolve-Path $SpecPath).Path   # Unreal runs from another folder: always pass the full path
$ErrorActionPreference = "Continue"
$spec = Get-Content $SpecPath -Raw | ConvertFrom-Json
$blend = "D:\Project_S_Main\Blender\MOdular_KIt\Models\MCG_StreetKits.blend"; $bl = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$ue = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'; $proj = 'C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\SAMAYA.uproject'
$plug = $spec.payloads.'ue5.8'; $exp = $spec.export; $mountName = $spec.mount.TrimStart('/')
"[1/5] export"; if (-not (Test-Path "$exp\pieces.json")) { & $bl -b $blend --python D:\Project_S_Main\Blender\MOdular_KIt\Scripts\mcg_export_pack.py -- $exp $spec.prefix $spec.kits 2>&1 | Select-String 'MCGPACKEXPORT|Traceback' }
"[2/5] thumbnails"; if (-not (Test-Path "$exp\thumbs")) { foreach ($kit in $spec.kits.Split(',')) { $env:MCG_FAST_RENDER = "1"; & $bl -b $blend --python D:\Project_S_Main\Blender\MOdular_KIt\Scripts\mcg_render_pieces.py -- $kit "$exp\thumbs" 256 2>&1 | Select-String 'PIECES|Traceback' } }
"[3/5] plugin descriptor"
New-Item -ItemType Directory -Force "$plug\Content" | Out-Null
@{FileVersion=3;Version=1;VersionName=$spec.version;FriendlyName="MCG Pack - $($spec.name)";Description="MAADS City Generator content pack $($spec.id). Content only, no code.";Category="MAADS";CreatedBy="MAADS";CanContainContent=$true;Installed=$false;Plugins=@(@{Name="MAADSCityGenerator";Enabled=$true})} | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$plug\$mountName.uplugin"
Copy-Item D:\Project_S_Main\Blender\MOdular_KIt\CREDITS_ThirdParty.md "$plug\CREDITS.md" -Force
"[4/5] unreal build"
$n = ((Get-Content "$exp\pieces.json" -Raw | ConvertFrom-Json).pieces).Count; $env:MCG_PACK_SPEC = $SpecPath
for ($i = 0; $i -lt $n; $i += 12) { $env:MCG_PACK_RANGE = "${i}:$([Math]::Min($i + 12, $n))"; & $ue $proj "-ExecutePythonScript=C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\Plugins\MAADSCityGenerator\Scripts\mcg_build_pack.py" -unattended -nosplash -nullrhi -stdout > "$exp\ue_batch_$i.log" 2>&1; "  batch $i exit $LASTEXITCODE $(Get-Date -Format HH:mm)" }
"[5/5] publish"; python C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\Plugins\MAADSCityGenerator\Scripts\mcg_publish_pack.py $SpecPath