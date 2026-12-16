<#
  debug.ps1 - sim6747's debugger sessions (`sim6747 --run --debug`, the commands gride's outlooks send it).
  Each <name>.cmds beside this file is a session: its first line, a comment, names the example project it runs
  (a folder of examples\projects, copied to a work folder and built there as GRIDE builds its Debug configuration:
  c90 -g, asm6x for the .s and every .asm, lnk6x with rts6xd.lib and the linker command file GRIDE writes); the
  rest is given to the debugger on its standard input. What it prints is compared with <name>.expected, the
  addresses in it written 0x........ so that a change in the code's size is not a difference. A session that has
  not ended in -Seconds is stopped and fails - the fault of 1.10 this was written for was a program that never
  ended.

    timer-read   sim6747 1.11 (the full-scale audit of 2026-12-16, debug finding 1): a stop two lines after
                 `TCR = 0x80`, the locals read there - which flushes the stores in flight - and the program
                 continued: the timer must have started, ten ticks and a normal end. 1.10 put the store into
                 plain memory and the program waited for ever.

    .\debug.ps1 [-Bin <toolchain folder>] [-Filter <regex>] [-Seconds 60]
#>
param([string]$Bin = "", [string]$Filter = "", [int]$Seconds = 60)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$repo = (Resolve-Path (Join-Path $here '..\..\..\..')).Path
if (-not $Bin) { $Bin = (Resolve-Path (Join-Path $repo 'GRIDEd\x64\Release')).Path }
$lib = Join-Path $Bin 'lib\tms6747'
$work = Join-Path $env:TEMP 'sim6747-debug'
if (Test-Path $work) { Remove-Item $work -Recurse -Force }
New-Item -ItemType Directory $work | Out-Null

function Tool([string]$tool, [string[]]$a) {
    $o = & (Join-Path $Bin "$tool.exe") @a 2>&1
    if ($LASTEXITCODE -ne 0) { throw "$tool failed:`n$($o -join "`n")" }
}

$failed = 0; $ran = 0
foreach ($cmds in @(Get-ChildItem $here -Filter *.cmds | Where-Object { -not $Filter -or $_.Name -match $Filter })) {
    $ran++
    $name = $cmds.BaseName
    try {
        $all = @(Get-Content $cmds.FullName)
        if ($all[0] -notmatch '^#\s*project:\s*(\S+)') { throw "the first line of $($cmds.Name) is '# project: <folder of examples\projects>'" }
        $project = Join-Path $repo "examples\projects\$($Matches[1])"
        $dir = Join-Path $work $name
        New-Item -ItemType Directory $dir | Out-Null
        Copy-Item (Join-Path $project '*') $dir -Include *.c, *.h, *.asm
        @('--rom_model', '--stack_size=0x100000', '--heap_size=0x1000000', '--args=0x1000', 'MEMORY', '{', '    RAM : origin = 0xC0000000, length = 0x04000000', '}',
          'SECTIONS', '{', '    .text        > RAM', '    .const       > RAM', '    .data        > RAM', '    .bss         > RAM',
          '    .far         > RAM', '    .fardata     > RAM', '    .neardata    > RAM', '    .rodata      > RAM', '    .cinit       > RAM',
          '    .init_array  > RAM', '    .switch      > RAM', '    .cio         > RAM', '    .stack       > RAM', '    .sysmem      > RAM',
          '    .args        > RAM', '    .vm6747.eh   > RAM', '    .c6xabi.exidx > RAM', '    .c6xabi.extab > RAM', '    vectors      > RAM', '}') |
            Set-Content -Encoding ASCII (Join-Path $dir 'ti-link.cmd')
        # built in the folder, by bare names: the debugger then names the source as the session's `break main.c:53` does
        Push-Location $dir
        try {
            $objs = @()
            foreach ($c in @(Get-ChildItem -Filter *.c)) {
                Tool c90 @('-S', $c.Name, '-o', "$($c.BaseName).s", '-arch', 'tms6747', '-g', '-nologo')
                Tool asm6x @("$($c.BaseName).s", '-o', "$($c.BaseName).obj")
                $objs += "$($c.BaseName).obj"
            }
            foreach ($a in @(Get-ChildItem -Filter *.asm)) {
                Tool asm6x @($a.Name, '-o', "$($a.BaseName).obj")
                $objs += "$($a.BaseName).obj"
            }
            Tool lnk6x (@('-mv6740', '--abi=eabi', '-i', $lib, 'ti-link.cmd') + $objs + @('-l', 'rts6xd.lib', '-o', "$name.out"))

            $t = [Diagnostics.Stopwatch]::StartNew()
            # the commands from a file of bytes, as a shell's `<` gives them (a writer on the process's input would begin with a
            # byte-order mark, and the first command with it)
            [IO.File]::WriteAllText((Join-Path $dir 'session.in'), ((($all | Select-Object -Skip 1) -join "`n") + "`n"), [Text.Encoding]::ASCII)
            $p = Start-Process -FilePath (Join-Path $Bin 'sim6747.exe') -ArgumentList '--run', '--debug', "$name.out" -WorkingDirectory $dir `
                 -RedirectStandardInput (Join-Path $dir 'session.in') -RedirectStandardOutput (Join-Path $dir 'session.out') `
                 -RedirectStandardError (Join-Path $dir 'session.err') -NoNewWindow -PassThru
            $ended = $p.WaitForExit($Seconds * 1000)
            if (-not $ended) { $p.Kill(); $p.WaitForExit() }      # this session's own process, and no other
            $text = [IO.File]::ReadAllText((Join-Path $dir 'session.out'))
        } finally { Pop-Location }
        $said = ([regex]::Replace($text.Replace("`r`n", "`n"), '0x[0-9a-fA-F]{8}', '0x........'))
        $want = ([IO.File]::ReadAllText([IO.Path]::ChangeExtension($cmds.FullName, '.expected'))).Replace("`r`n", "`n")
        if (-not $ended) {
            $failed++
            "${name}: NOT ENDED in $Seconds s - stopped; it had said:"
            ($said -split "`n") | Select-Object -Last 6 | ForEach-Object { "    $_" }
        }
        elseif ($said -ceq $want) { "{0}: the same as {0}.expected ({1:N1} s)" -f $name, $t.Elapsed.TotalSeconds }
        else {
            $failed++
            "${name}: DIFFERS from $name.expected"
            [IO.File]::WriteAllText((Join-Path $work "$name.said"), $said)
            Compare-Object ($want -split "`n") ($said -split "`n") | Select-Object -First 8 | ForEach-Object { "    $($_.SideIndicator) $($_.InputObject)" }
        }
    } catch {
        $failed++
        "${name}: $($_.Exception.Message.Split("`n")[0..3] -join ' | ')"
    }
}
"$($ran - $failed) of $ran sessions as expected"
exit $(if ($failed -gt 0) { 1 } else { 0 })
