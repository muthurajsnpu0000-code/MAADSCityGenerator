param([string]$SpecPath = "C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\Plugins\MAADSCityGenerator\Config\Packs\maads.polyhaven.json", [int]$Batch = 40)
# Poly Haven material pack: descriptor -> Unreal build in batches -> pieces.json -> publish to the library.
$SpecPath = (Resolve-Path $SpecPath).Path
$spec = Get-Content $SpecPath -Raw | ConvertFrom-Json
$ue = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'; $proj = 'C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\SAMAYA.uproject'
$plug = $spec.payloads.'ue5.8'; $src = $spec.export; $mountName = $spec.mount.TrimStart('/')
New-Item -ItemType Directory -Force "$plug\Content" | Out-Null
@{FileVersion=3;Version=1;VersionName=$spec.version;FriendlyName="MCG Pack - $($spec.name)";Description="MAADS City Generator material pack $($spec.id). Content only.";Category="MAADS";CreatedBy="MAADS";CanContainContent=$true;Installed=$false;Plugins=@(@{Name="MAADSCityGenerator";Enabled=$true})} | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 "$plug\$mountName.uplugin"
"Textures by Poly Haven (https://polyhaven.com), CC0 public domain. Thank you Poly Haven." | Set-Content -Encoding utf8 "$plug\CREDITS.md"
$n = @((Get-Content "$src\index.json" -Raw | ConvertFrom-Json).PSObject.Properties).Count; $env:MCG_PACK_SPEC = $SpecPath
"[build] $n textures"
for ($i = 0; $i -lt $n; $i += $Batch) { $env:MCG_PACK_RANGE = "${i}:$([Math]::Min($i + $Batch, $n))"; & $ue $proj "-ExecutePythonScript=C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\Plugins\MAADSCityGenerator\Scripts\mcg_build_texpack.py" -unattended -nosplash -nullrhi -stdout > "$src\ue_batch_$i.log" 2>&1; "  batch $i exit $LASTEXITCODE $(Get-Date -Format HH:mm)" }
python -c "import json,sys; s=sys.argv[1]; i=json.load(open(s+'/index.json')); json.dump({'pieces':[{'id':'MCG-PH-'+k,'name':k,'category':(v['categories'] or ['misc'])[0],'size_cm':[v['size_cm'],v['size_cm'],0]} for k,v in sorted(i.items())]},open(s+'/pieces.json','w'))" $src
"[publish]"; python C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\Plugins\MAADSCityGenerator\Scripts\mcg_publish_pack.py $SpecPath
