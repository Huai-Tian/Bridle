param(
    [switch]$RequireAdmin
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$Dist = Join-Path $Root "dist"
$Bridle = Join-Path $Dist "bridle.exe"
$Mustang64 = Join-Path $Dist "tests\bridle_mustang64.exe"
$Mustang32 = Join-Path $Dist "tests\bridle_mustang32.exe"

if (-not (Test-Path $Bridle) -or -not (Test-Path $Mustang64) -or -not (Test-Path $Mustang32)) {
    throw "Missing build artifacts in $Dist. Run scripts\build.ps1 first."
}

$IsAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)

$Tmp = Join-Path $env:TEMP ("bridle_ci_" + [Guid]::NewGuid().ToString("N"))
$HomeDir = Join-Path $Tmp "home"
$RulesDir = Join-Path $HomeDir "rules"
$AppDir = Join-Path $Tmp "FakeSuite"
$AppSubDir = Join-Path $AppDir "bin"
$OutDir = Join-Path $Tmp "OutsideTools"
$Sandbox = Join-Path $Tmp "sandbox"
$HiddenDir = Join-Path $Sandbox "SecretVault"
$AllowedSub = Join-Path $HiddenDir "PublicOK"
$VisibleDir = Join-Path $Sandbox "NormalDocs"

New-Item -ItemType Directory -Force -Path $RulesDir, $AppSubDir, $OutDir, $AllowedSub, $VisibleDir | Out-Null
Set-Content -Path (Join-Path $HiddenDir "secret.txt") -Value "TOP_SECRET" -Encoding UTF8
Set-Content -Path (Join-Path $AllowedSub "ok.txt") -Value "ALLOWED_CONTENT" -Encoding UTF8
Set-Content -Path (Join-Path $Sandbox "wallet_prod.kdbx") -Value "REGEX_SECRET" -Encoding UTF8

# Mock multi-arch target directory + excluded uninstaller + unrelated out-of-dir copies
$Suite64 = Join-Path $AppDir "MainApp64.exe"
$Suite32 = Join-Path $AppSubDir "Telemetry32.exe"
$SuiteUninst = Join-Path $AppDir "uninst_fake.exe"
$OutOfDir64 = Join-Path $OutDir "ExternalProbe64.exe"
$OutOfDir32 = Join-Path $OutDir "ExternalProbe32.exe"
$SameNameOutside = Join-Path $OutDir "MainApp64.exe"

Copy-Item $Mustang64 $Suite64
Copy-Item $Mustang32 $Suite32
Copy-Item $Mustang64 $SuiteUninst
Copy-Item $Mustang64 $OutOfDir64
Copy-Item $Mustang32 $OutOfDir32
Copy-Item $Mustang64 $SameNameOutside

# Pick a real running svchost.exe PID to verify EnumProcesses (PSAPI) hiding as well
$SvchostPid = (Get-Process -Name svchost | Select-Object -First 1).Id

# Start a temporary loopback TCP listener on an ephemeral high port to test port hiding + active connect blocking
$TcpListener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
$TcpListener.Start()
$TestPort = ([System.Net.IPEndPoint]$TcpListener.LocalEndpoint).Port
$env:HTTP_PROXY = "http://127.0.0.1:$TestPort"

# Create test HKCU registry keys
$RegParent = "Software\BridleAttackTest_" + [Guid]::NewGuid().ToString("N").Substring(0, 8)
New-Item -Path "HKCU:\$RegParent\HiddenLiteral" -Force | Out-Null
New-Item -Path "HKCU:\$RegParent\SecretWallet99" -Force | Out-Null
New-Item -Path "HKCU:\$RegParent\VisibleSibling" -Force | Out-Null

$env:BRIDLE_HOME = $HomeDir

function Assert-Contains([string]$Text, [string]$Expected, [string]$Label) {
    if (-not $Text.Contains($Expected)) {
        Write-Host "FAILED [$Label]: expected '$Expected'" -ForegroundColor Red
        Write-Host "--- Actual Output ---"
        Write-Host $Text
        throw "Assertion failed: $Label"
    }
    Write-Host "  PASS: $Label" -ForegroundColor Green
}

function Assert-AllBlocked([string]$Text, [string]$Prefix) {
    Assert-Contains $Text "[$Prefix] DEBUGGER:NO" "$Prefix sees no debugger"
    Assert-Contains $Text "[$Prefix] DIR_SEES_HIDDEN:NO" "$Prefix dir enum hides folder"
    Assert-Contains $Text "[$Prefix] FIND_DIRECT_HIDDEN:NO" "$Prefix FindFirstFile direct probe blocked"
    Assert-Contains $Text "[$Prefix] OPEN_HIDDEN:NO" "$Prefix CreateFile blocked"
    Assert-Contains $Text "[$Prefix] ATTR_HIDDEN_DIR:NO" "$Prefix GetFileAttributes(dir) blocked"
    Assert-Contains $Text "[$Prefix] ATTR_HIDDEN_FILE:NO" "$Prefix GetFileAttributes(file) blocked"
    Assert-Contains $Text "[$Prefix] ATTREX_HIDDEN:NO" "$Prefix GetFileAttributesEx blocked"
    Assert-Contains $Text "[$Prefix] EXTPATH_HIDDEN:NO" "$Prefix \\?\ uppercase bypass blocked"
    Assert-Contains $Text "[$Prefix] SLASH_HIDDEN:NO" "$Prefix forward-slash bypass blocked"
    Assert-Contains $Text "[$Prefix] DIR_SEES_REGEX:NO" "$Prefix dir hides regex .kdbx"
    Assert-Contains $Text "[$Prefix] OPEN_REGEX:NO" "$Prefix CreateFile hides regex .kdbx"
    Assert-Contains $Text "[$Prefix] ATTR_REGEX:NO" "$Prefix GetFileAttributes hides regex .kdbx"
    Assert-Contains $Text "[$Prefix] DIR_SEES_VISIBLE:YES" "$Prefix normal folder stays visible"
    Assert-Contains $Text "[$Prefix] ATTR_VISIBLE:YES" "$Prefix normal GetFileAttributes works"
    Assert-Contains $Text "[$Prefix] OPEN_ALLOWED:YES" "$Prefix allow override (CreateFile) works"
    Assert-Contains $Text "[$Prefix] ATTR_ALLOWED:YES" "$Prefix allow override (GetFileAttributes) works"
    Assert-Contains $Text "[$Prefix] PROC_TOOLHELP:NO" "$Prefix Toolhelp hides svchost via regex"
    Assert-Contains $Text "[$Prefix] PROC_PSAPI:NO" "$Prefix PSAPI EnumProcesses hides svchost PID"
    Assert-Contains $Text "[$Prefix] REG_ENUM_HIDDEN:NO" "$Prefix RegEnumKeyEx hides literal"
    Assert-Contains $Text "[$Prefix] REG_OPEN_HIDDEN:NO" "$Prefix RegOpenKeyEx hides literal"
    Assert-Contains $Text "[$Prefix] REG_CREATE_HIDDEN:NO" "$Prefix RegCreateKeyEx probe blocked"
    Assert-Contains $Text "[$Prefix] REG_ENUM_REGEX:NO" "$Prefix RegEnumKeyEx hides regex"
    Assert-Contains $Text "[$Prefix] REG_OPEN_REGEX:NO" "$Prefix RegOpenKeyEx hides regex"
    Assert-Contains $Text "[$Prefix] REG_ENUM_VISIBLE:YES" "$Prefix reg sibling stays visible"
    Assert-Contains $Text "[$Prefix] NET_TCP_SEES_PORT:NO" "$Prefix GetExtendedTcpTable hides local port"
    Assert-Contains $Text "[$Prefix] NET_CONNECT_PORT:NO" "$Prefix active connect(127.0.0.1:port) refused"
    Assert-Contains $Text "[$Prefix] NET_MAC_MASKED:YES" "$Prefix GetAdaptersAddresses masks MAC fingerprint"
    Assert-Contains $Text "[$Prefix] NET_ARP_COUNT:0" "$Prefix GetIpNetTable hides LAN ARP neighbors"
    Assert-Contains $Text "[$Prefix] NET_LAN_BLOCKED:YES" "$Prefix RFC1918 LAN scan blocked"
    Assert-Contains $Text "[$Prefix] NET_ICMP_BLOCKED:YES" "$Prefix LAN ICMP ping blocked"
    Assert-Contains $Text "[$Prefix] NET_PROXY_ENV:NO" "$Prefix HTTP_PROXY env hidden"
    Assert-Contains $Text "[$Prefix] NET_WINHTTP_PROXY_HIDDEN:YES" "$Prefix late-loaded WinHTTP proxy hidden"
}

$IfeoApplied = $false

try {
    $RegParentRe = $RegParent.Replace('\', '\\')
    $BaseRule = @{
        version = 1
        name = "Attack Surface Baseline"
        enabled = $true
        restrict = @{
            fs = @{
                hide = @($HiddenDir, 're:.*\.kdbx$')
                allow = @($AllowedSub)
            }
            process = @{
                hide = @('re:^svchost\.exe$')
            }
            registry = @{
                hide = @(
                    "HKCU\$RegParent\HiddenLiteral",
                    "re:HKCU\\$RegParentRe\\SecretWallet[0-9]+"
                )
            }
            network = @{
                hide_adapters = @('re:(wintun|wireguard|clash)')
                mask_mac = $true
                hide_arp = $true
                hide_lan = $true
                hide_ports = @($TestPort)
                hide_proxy = $true
            }
        }
    } | ConvertTo-Json -Depth 6
    Set-Content -Path (Join-Path $RulesDir "base.json") -Value $BaseRule -Encoding UTF8

    $SuiteRule = @{
        version = 1
        name = "FakeSuite Whole Dir"
        enabled = $true
        extends = @("base")
        target = @{
            include = @($AppDir)
            exclude = @("*\uninst*.exe")
        }
    } | ConvertTo-Json -Depth 6
    Set-Content -Path (Join-Path $RulesDir "fakesuite.json") -Value $SuiteRule -Encoding UTF8

    $CommonArgs = @(
        "--dir", $Sandbox,
        "--hidden-name", "SecretVault",
        "--regex-file", "wallet_prod.kdbx",
        "--visible-name", "NormalDocs",
        "--allow-file", (Join-Path $AllowedSub "ok.txt"),
        "--proc", "svchost.exe",
        "--proc-pid", "$SvchostPid",
        "--reg-parent", $RegParent,
        "--reg-hidden", "HiddenLiteral",
        "--reg-regex", "SecretWallet99",
        "--reg-visible", "VisibleSibling",
        "--net-port", "$TestPort",
        "--net-check"
    )

    Write-Host "`n[1/10] Rule validate & directory PE discovery (x64 + x86 + exclude)..."
    $valOut = (& $Bridle validate 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "validate failed: $valOut" }
    Assert-Contains $valOut "1 x64, 1 x86" "Discovered 1 x64 + 1 x86 (excluded uninst_fake.exe)"
    Assert-Contains $valOut "mainapp64.exe" "Discovered MainApp64.exe"
    Assert-Contains $valOut "telemetry32.exe" "Discovered Telemetry32.exe"

    Write-Host "`n[2/10] Offline explain (dir match, exclude, regex fs/proc/reg)..."
    $expMatch = (& $Bridle explain $Suite32 --fs (Join-Path $Sandbox "wallet_prod.kdbx") --proc svchost.exe --reg "HKCU\$RegParent\SecretWallet99" 2>&1 | Out-String)
    Assert-Contains $expMatch "Matched rules: fakesuite" "Directory rule matched Telemetry32.exe"
    Assert-Contains $expMatch "wallet_prod.kdbx' -> HIDDEN" "Regex FS hidden in explain"
    Assert-Contains $expMatch "PROC 'svchost.exe' -> HIDDEN" "Regex PROC hidden in explain"
    Assert-Contains $expMatch "-> HIDDEN" "Regex REG hidden in explain"
    $expExcl = (& $Bridle explain $SuiteUninst 2>&1 | Out-String)
    Assert-Contains $expExcl "Matched rules: none" "Excluded uninst_fake.exe does not match"

    $statusJson = (& $Bridle --json status 2>&1 | Out-String) | ConvertFrom-Json
    if (-not $statusJson.ok -or $statusJson.discovered.x64 -ne 1 -or $statusJson.discovered.x86 -ne 1) {
        throw "bridle --json status returned unexpected payload"
    }
    Write-Host "  PASS: bridle --json status schema valid (x64=1, x86=1)" -ForegroundColor Green

    Write-Host "`n[3/10] Unbridled baseline sanity check (every probe sees real targets)..."
    $rawOut = (& $Suite64 --tag BASE @CommonArgs 2>&1 | Out-String)
    Assert-Contains $rawOut "[BASE:x64] DIR_SEES_HIDDEN:YES" "Baseline sees hidden dir"
    Assert-Contains $rawOut "[BASE:x64] FIND_DIRECT_HIDDEN:YES" "Baseline FindFirstFile direct sees hidden"
    Assert-Contains $rawOut "[BASE:x64] ATTR_HIDDEN_DIR:YES" "Baseline GetFileAttributes(dir) sees hidden"
    Assert-Contains $rawOut "[BASE:x64] ATTREX_HIDDEN:YES" "Baseline GetFileAttributesEx sees hidden"
    Assert-Contains $rawOut "[BASE:x64] EXTPATH_HIDDEN:YES" "Baseline \\?\ path sees hidden"
    Assert-Contains $rawOut "[BASE:x64] PROC_TOOLHELP:YES" "Baseline Toolhelp sees svchost"
    Assert-Contains $rawOut "[BASE:x64] PROC_PSAPI:YES" "Baseline PSAPI sees svchost PID"
    Assert-Contains $rawOut "[BASE:x64] REG_CREATE_HIDDEN:YES" "Baseline RegCreateKeyEx probes hidden key"
    Assert-Contains $rawOut "[BASE:x64] NET_TCP_SEES_PORT:YES" "Baseline TcpTable sees listening port"
    Assert-Contains $rawOut "[BASE:x64] NET_CONNECT_PORT:YES" "Baseline active connect reaches listening port"
    Assert-Contains $rawOut "[BASE:x64] NET_PROXY_ENV:YES" "Baseline sees HTTP_PROXY env"

    Write-Host "`n[4/10] Topology 1: Main(x64) -> ChildProcess(x64)..."
    $out4 = (& $Bridle run --wait $Suite64 --tag M64 --spawn $Suite64 --spawn-tag C64 @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out4 "M64:x64"
    Assert-AllBlocked $out4 "C64:x64"

    Write-Host "`n[5/10] Topology 2: Main(x64) -> ChildProcess(x86)..."
    $out5 = (& $Bridle run --wait $Suite64 --tag M64 --spawn $Suite32 --spawn-tag C32 @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out5 "C32:x86"

    Write-Host "`n[6/10] Topology 3: Main(x64) -> Process(x86) [DETACHED + Spoofed PPID]..."
    # Spoof parent PID to current PowerShell PID (different from MainApp64.exe)
    $out6 = (& $Bridle run --wait $Suite64 --tag M64 --spawn $OutOfDir32 --spawn-tag SPOOF32 --spoof-ppid $PID @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out6 "SPOOF32:x86"

    Write-Host "`n[7/10] Topology 4: Main(x64) -> Process (not same dir, DETACHED)..."
    $out7 = (& $Bridle run --wait $Suite64 --tag M64 --spawn $OutOfDir64 --spawn-tag OUT64 --detached @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out7 "OUT64:x64"

    Write-Host "`n[8/10] Topology 5: 3-Hop Cross-Arch Main(x64) -> Process(x86) -> Main(x64)..."
    $out8 = (& $Bridle run --wait $Suite64 --tag HOP0 --spawn $OutOfDir32 --spawn-tag HOP1 --hop2 $Suite64 --hop2-tag HOP2 @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out8 "HOP0:x64"
    Assert-AllBlocked $out8 "HOP1:x86"
    Assert-AllBlocked $out8 "HOP2:x64"

    Write-Host "`n[9/10] Direct x86 -> x86 & x86 -> x64 + Incidental Audit Stats..."
    $out9a = (& $Bridle run --wait $Suite32 --tag P32 --spawn $OutOfDir32 --spawn-tag C32 @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out9a "P32:x86"
    Assert-AllBlocked $out9a "C32:x86"
    $out9b = (& $Bridle run --wait $Suite32 --tag P32 --spawn $OutOfDir64 --spawn-tag C64 @CommonArgs 2>&1 | Out-String)
    Assert-AllBlocked $out9b "C64:x64"

    $statsOut = (& $Bridle stats fakesuite 2>&1 | Out-String)
    Assert-Contains $statsOut "[fakesuite] total blocked:" "Stats header present"
    Assert-Contains $statsOut "[mainapp64.exe]" "Stats records x64 process"
    Assert-Contains $statsOut "[telemetry32.exe]" "Stats records x86 process"
    Assert-Contains $statsOut "[externalprobe32.exe]" "Stats records out-of-dir x86 process"
    Assert-Contains $statsOut "[externalprobe64.exe]" "Stats records out-of-dir x64 process"
    Assert-Contains $statsOut "(net)" "Stats records network blocks"

    Write-Host "`n[10/11] Whitelist mode (zero-allow gives nothing + scoped allow preserves ancestor traversal)..."
    $WlZeroRule = Join-Path $Tmp "wl_zero.json"
    @{
        version = 1
        name    = "WL Zero"
        enabled = $true
        mode    = "whitelist"
        restrict = @{
            fs       = @{ allow = @() }
            process  = @{ allow = @() }
            registry = @{ allow = @() }
        }
    } | ConvertTo-Json -Depth 6 | Set-Content -Path $WlZeroRule -Encoding UTF8

    $outWl0 = (& $Bridle run --wait --rule $WlZeroRule $Suite64 --tag WL0 @CommonArgs 2>&1 | Out-String)
    Assert-Contains $outWl0 "[WL0:x64] DIR_SEES_VISIBLE:NO" "WL0 hides even normal visible folder"
    Assert-Contains $outWl0 "[WL0:x64] OPEN_ALLOWED:NO" "WL0 blocks opening file when allow is empty"
    Assert-Contains $outWl0 "[WL0:x64] PROC_TOOLHELP:NO" "WL0 hides svchost in Toolhelp"
    Assert-Contains $outWl0 "[WL0:x64] PROC_PSAPI:NO" "WL0 hides svchost in PSAPI"
    Assert-Contains $outWl0 "[WL0:x64] REG_ENUM_VISIBLE:NO" "WL0 hides visible reg key when allow is empty"

    $WlScopedRule = Join-Path $Tmp "wl_scoped.json"
    @{
        version = 1
        name    = "WL Scoped"
        enabled = $true
        mode    = "whitelist"
        restrict = @{
            fs       = @{ allow = @($VisibleDir, $AllowedSub) }
            process  = @{ allow = @("svchost.exe") }
            registry = @{ allow = @("HKCU\$RegParent\VisibleSibling") }
        }
    } | ConvertTo-Json -Depth 6 | Set-Content -Path $WlScopedRule -Encoding UTF8

    $outWlS = (& $Bridle run --wait --rule $WlScopedRule $Suite64 --tag WLS @CommonArgs 2>&1 | Out-String)
    Assert-Contains $outWlS "[WLS:x64] DIR_SEES_VISIBLE:YES" "WLS ancestor traversal exposes allowed dir"
    Assert-Contains $outWlS "[WLS:x64] OPEN_ALLOWED:YES" "WLS opens explicitly allowed file"
    Assert-Contains $outWlS "[WLS:x64] DIR_SEES_HIDDEN:YES" "WLS ancestor traversal exposes parent of allowed sub-dir"
    Assert-Contains $outWlS "[WLS:x64] OPEN_HIDDEN:NO" "WLS blocks non-allowed file inside ancestor dir"
    Assert-Contains $outWlS "[WLS:x64] DIR_SEES_REGEX:NO" "WLS hides non-allowed sibling file"
    Assert-Contains $outWlS "[WLS:x64] PROC_TOOLHELP:YES" "WLS allows explicitly whitelisted svchost"
    Assert-Contains $outWlS "[WLS:x64] REG_ENUM_VISIBLE:YES" "WLS ancestor traversal exposes allowed reg key"
    Assert-Contains $outWlS "[WLS:x64] REG_ENUM_HIDDEN:NO" "WLS hides non-allowed sibling reg key"
    Assert-Contains $outWlS "[WLS:x64] REG_OPEN_HIDDEN:NO" "WLS blocks opening non-allowed reg key"

    Write-Host "`n[11/11] Live IFEO apply -> transparent double-click launch -> same-name non-target passthrough -> reset..."
    if (-not $IsAdmin) {
        if ($RequireAdmin) {
            throw "Suite [11/11] requires Administrator privileges (-RequireAdmin set)."
        }
        Write-Host "  SKIP: Not running as Administrator (run elevated or in CI to execute live IFEO suite)." -ForegroundColor Yellow
    } else {
        $dryOut = (& $Bridle apply --dry-run 2>&1 | Out-String)
        Assert-Contains $dryOut "[DRY-RUN] IFEO reconcile summary:" "IFEO dry-run succeeded"
        Assert-Contains $dryOut "mainapp64.exe" "Dry-run plans MainApp64.exe"
        Assert-Contains $dryOut "telemetry32.exe" "Dry-run plans Telemetry32.exe"

        $applyOut = (& $Bridle apply 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "bridle apply failed: $applyOut" }
        $IfeoApplied = $true

        # Launch target binaries DIRECTLY (no bridle run!) and capture output via --out-file
        $ifeoOut64File = Join-Path $Tmp "ifeo_out64.txt"
        $ifeoOut32File = Join-Path $Tmp "ifeo_out32.txt"
        $ifeoOutPassFile = Join-Path $Tmp "ifeo_out_pass.txt"

        & $Suite64 --tag IFEO64 --out-file $ifeoOut64File @CommonArgs | Out-Null
        & $Suite32 --tag IFEO32 --out-file $ifeoOut32File @CommonArgs | Out-Null
        & $SameNameOutside --tag PASS64 --out-file $ifeoOutPassFile @CommonArgs | Out-Null

        # Wait briefly for IFEO-redirected processes to complete and flush output files
        for ($w = 0; $w -lt 50; $w++) {
            if ((Test-Path $ifeoOut64File) -and (Test-Path $ifeoOut32File) -and (Test-Path $ifeoOutPassFile)) { break }
            Start-Sleep -Milliseconds 100
        }

        Assert-AllBlocked (Get-Content -Raw $ifeoOut64File) "IFEO64:x64"
        Assert-AllBlocked (Get-Content -Raw $ifeoOut32File) "IFEO32:x86"

        $passText = Get-Content -Raw $ifeoOutPassFile
        Assert-Contains $passText "[PASS64:x64] DIR_SEES_HIDDEN:YES" "Same-name exe outside rule dir launches unmodified"
        Assert-Contains $passText "[PASS64:x64] ATTR_HIDDEN_DIR:YES" "Same-name exe outside rule dir sees attributes"

        $resetOut = (& $Bridle reset 2>&1 | Out-String)
        if ($LASTEXITCODE -ne 0) { throw "bridle reset failed: $resetOut" }
        $IfeoApplied = $false
        Assert-Contains $resetOut "Removed" "IFEO reset cleaned all triggers"
    }

    Write-Host "`nALL ATTACK-SURFACE TEST SUITES PASSED!" -ForegroundColor Cyan
} finally {
    if ($TcpListener) { $TcpListener.Stop() }
    Remove-Item Env:HTTP_PROXY -ErrorAction SilentlyContinue
    if ($IfeoApplied) {
        & $Bridle reset 2>&1 | Out-Null
    }
    Remove-Item -Path "HKCU:\$RegParent" -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -Path $Tmp -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item Env:BRIDLE_HOME -ErrorAction SilentlyContinue
}
