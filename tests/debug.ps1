<#
  debug.ps1 - sim6747's debugger sessions (`sim6747 --run --debug`, the commands gride's outlooks send it).
  Each <name>.cmds beside this file is a session. Its first lines, comments, say what it runs:
    # project: <folder>      a folder of examples\projects, or
    # source: <folder>       a folder of sources\ beside this file (the reproducers kept by the full-scale audit's
                             regression package, 2026-12-16)
    # replace: <file> | <text> | <new text>     (any number) a change to a copied file before the build
    # seconds: <n>           the session's limit, when it is not -Seconds
    # known-failing: <why>   a session for a fault not yet mended: reported as "known", not counted, while it is not
                             as expected; counted as a failure once it is - the package that mends it takes the line out
  The folder is copied to a work folder and built there as GRIDE builds its Debug configuration: c90 -g for each .c,
  cpp11 -g for each .cpp, asm6x for the .s and every .asm, lnk6x with rts6xd.lib and the linker command file GRIDE
  writes. The rest of the file is given to the debugger on its standard input. What it prints is compared with
  <name>.expected, the addresses in it written 0x........ so that a change in the code's size is not a difference;
  or, where the exact words are not the point, checked against <name>.check - one pattern a line, each a regular
  expression on a line of what was said:
    + <regex>    such a line must be said, after the line the previous '+' matched
    = <regex>    such a line must be said, anywhere
    - <regex>    no line may match
  A session that has not ended in its limit is stopped and fails - the fault of 1.10 this was written for was a
  program that never ended.

    timer-read   sim6747 1.11 (the full-scale audit of 2026-12-16, debug finding 1): a stop two lines after
                 `TCR = 0x80`, the locals read there - which flushes the stores in flight - and the program
                 continued: the timer must have started, ten ticks and a normal end. 1.10 put the store into
                 plain memory and the program waited for ever.
    timer700-next, timer700-isr
                 D2 (known failing until WP1.5, sim6747 1.13): the timer at a period of 700 clocks. 40 `next`s in
                 main's loop stay in main; inside the routine `backtrace` is timer_isr, <interrupt>, main at 53 or
                 54, and `finish` stops in main.
    fault-null, fault-call, fault-abort, fault-throw
                 D3 (known failing until WP1.5): a store through a null pointer, a call to no code, abort(), an
                 exception nothing catches - each stops as gdb does ("Program received signal ..."), at its line,
                 with the stack kept; none ends the session "with code 106".

    unaligned    sim6747 1.12 (the audit's compilers finding 5): a run of .\unaligned, whose objects TI's cl6x
                 built (unaligned\ti-src\build.cmd): the three cl6x's -O2 code and the 16-bit forms of LDNW,
                 STNW, LDNDW and STNDW (all but the register-indexed doubleword one), on addresses 1, 2 and 3
                 past a word. 1.11 rounded the 16-bit LDNW, STNW and two LDNDW forms down to a word: dot16 gave
                 120, not 136.

    interrupt-step  sim6747 1.13 (debug finding 2): the timer example, its interrupt every 700 clocks
                 (.\interrupt-step): a stop in timer_isr, whose backtrace is the routine, <interrupt> and main;
                 finish back to main; forty nexts that stay in main while the interrupts come. 1.12 showed
                 bogus frames, and a next ran away into the routine.
    interrupt-return  sim6747 1.13 (the review of WP1.5, R1 and R2): a loop of calls whose helper the routine
                 calls too (.\interrupt-return), its interrupt every 4001 clocks: 120 steps through helper and
                 leaf that never stop in the routine, 160 nexts that stay where they were, a stop in the routine
                 and finish out of it with no <interrupt> left behind. The interrupt's frame goes when the
                 machine says the routine returned (B IRP), not when the PC reaches IRP's address: as first
                 written, 1.13 stepped into the routine and a next ran to the end of the program.
    null-store, bad-call, abort-call, uncaught  sim6747 1.13 (debug finding 3): a store through a null
                 pointer, a call to where there is no memory, abort(), and a C++ exception nothing catches
                 (uncaught\main.cpp, by cpp11). Each stops as gdb stops on a signal - SIGSEGV or SIGABRT, the
                 line, a backtrace that holds main, the locals - and a continue ends it with the signal. 1.12
                 ended the session ("exited with code 0106"), or ran abort to its end.
    <name>-vm    the same sessions on vm6747 1.8, the shell's other machine.

  A first line `# project: ./<folder>` names a folder beside this file instead; the objects (.obj) in it are
  linked as they are - but one with a .c, .cpp or .asm of its name there is built from that, not linked twice -
  and a .cpp in it is compiled by cpp11. A head line `# machine: vm6747` runs the session on vm6747 --debug,
  given the folder's assembly (the compilers' .s and the .asm), as Black does with no .out. Besides addresses,
  the run-time's source paths are written <repo>\ up to toolchain\: they name the checkout that built rts6xd.lib.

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

# what was said against <name>.check: '' when it holds, else the first pattern that does not
function Check([string[]]$said, [string]$file) {
    $at = 0
    foreach ($p in (Get-Content $file)) {
        if ($p -match '^\+\s(.*)$') {
            $re = $Matches[1]; $found = $false
            for ($i = $at; $i -lt $said.Count; $i++) { if ($said[$i] -match $re) { $at = $i + 1; $found = $true; break } }
            if (-not $found) { return "not said (in order): $re" }
        } elseif ($p -match '^=\s(.*)$') {
            $re = $Matches[1]
            if (-not @($said | Where-Object { $_ -match $re }).Count) { return "not said (anywhere): $re" }
        } elseif ($p -match '^-\s(.*)$') {
            $re = $Matches[1]
            $hit = @($said | Where-Object { $_ -match $re } | Select-Object -First 1)
            if ($hit.Count) { return "said, and must not be: $($hit[0])" }
        }
    }
    return ''
}

$failed = 0; $ran = 0; $known = 0
foreach ($cmds in @(Get-ChildItem $here -Filter *.cmds | Sort-Object Name | Where-Object { -not $Filter -or $_.Name -match $Filter })) {
    $ran++
    $name = $cmds.BaseName
    $why = $null
    try {
        $all = @(Get-Content $cmds.FullName)
        $head = @($all | ForEach-Object -Begin { $in = $true } -Process { if ($in -and $_ -match '^#') { $_ } else { $in = $false } })
        $commands = @($all | Select-Object -Skip $head.Count)
        $folder = $null; $replaces = @(); $limit = $Seconds; $vm = $false
        foreach ($h in $head) {
            if ($h -match '^#\s*project:\s*(\S+)') {
                $p0 = $Matches[1]
                $folder = if ($p0 -match '^\.[\\/]') { Join-Path $here $p0.Substring(2) } else { Join-Path $repo "examples\projects\$p0" }
            }
            elseif ($h -match '^#\s*source:\s*(\S+)') { $folder = Join-Path $here "sources\$($Matches[1])" }
            elseif ($h -match '^#\s*machine:\s*vm6747\s*$') { $vm = $true }      # the shell's other machine
            elseif ($h -match '^#\s*replace:\s*(.*?)\s*\|\s*(.*?)\s*\|\s*(.*)$') { $replaces += , @($Matches[1], $Matches[2], $Matches[3]) }
            elseif ($h -match '^#\s*seconds:\s*(\d+)') { $limit = [int]$Matches[1] }
            elseif ($h -match '^#\s*known-failing:\s*(.*)$') { $why = $Matches[1] }
        }
        if (-not $folder) { throw "$($cmds.Name) names no '# project: <folder of examples\projects, or ./<folder> beside this file>' or '# source: <folder of sources>'" }
        $dir = Join-Path $work $name
        New-Item -ItemType Directory $dir | Out-Null
        Copy-Item (Join-Path $folder '*') $dir -Include *.c, *.cpp, *.h, *.asm, *.obj
        foreach ($r in $replaces) {
            $f = Join-Path $dir $r[0]
            $text = [IO.File]::ReadAllText($f)
            if (-not $text.Contains($r[1])) { throw "replace: '$($r[1])' is not in $($r[0])" }
            [IO.File]::WriteAllText($f, $text.Replace($r[1], $r[2]))
        }
        @('--rom_model', '--stack_size=0x100000', '--heap_size=0x1000000', '--args=0x1000', 'MEMORY', '{', '    RAM : origin = 0xC0000000, length = 0x04000000', '}',
          'SECTIONS', '{', '    .text        > RAM', '    .const       > RAM', '    .data        > RAM', '    .bss         > RAM',
          '    .far         > RAM', '    .fardata     > RAM', '    .neardata    > RAM', '    .rodata      > RAM', '    .cinit       > RAM',
          '    .init_array  > RAM', '    .switch      > RAM', '    .cio         > RAM', '    .stack       > RAM', '    .sysmem      > RAM',
          '    .args        > RAM', '    .vm6747.eh   > RAM', '    .c6xabi.exidx > RAM', '    .c6xabi.extab > RAM', '    vectors      > RAM', '}') |
            Set-Content -Encoding ASCII (Join-Path $dir 'ti-link.cmd')
        # built in the folder, by bare names: the debugger then names the source as the session's `break main.c:53` does
        Push-Location $dir
        try {
            $objs = @(Get-ChildItem -Filter *.obj | Where-Object { -not (Test-Path "$($_.BaseName).c") -and -not (Test-Path "$($_.BaseName).cpp") -and -not (Test-Path "$($_.BaseName).asm") } | ForEach-Object { $_.Name })      # a test folder's own, built elsewhere
            foreach ($c in @(Get-ChildItem -Filter *.c)) {
                Tool c90 @('-S', $c.Name, '-o', "$($c.BaseName).s", '-arch', 'tms6747', '-g', '-nologo')
                Tool asm6x @("$($c.BaseName).s", '-o', "$($c.BaseName).obj")
                $objs += "$($c.BaseName).obj"
            }
            foreach ($c in @(Get-ChildItem -Filter *.cpp)) {
                Tool cpp11 @('-S', $c.Name, '-o', "$($c.BaseName).s", '-arch', 'tms6747', '-g', '-nologo')
                Tool asm6x @("$($c.BaseName).s", '-o', "$($c.BaseName).obj")
                $objs += "$($c.BaseName).obj"
            }
            foreach ($a in @(Get-ChildItem -Filter *.asm)) {
                Tool asm6x @($a.Name, '-o', "$($a.BaseName).obj")
                $objs += "$($a.BaseName).obj"
            }
            Tool lnk6x (@('-mv6740', '--abi=eabi', '-i', $lib, 'ti-link.cmd') + $objs + @('-l', 'rts6xd.lib', '-o', "$name.out"))
            # vm6747 runs the assembly itself, the compilers' .s and the folder's .asm, as Black does without a current .out
            $machine = if ($vm) { 'vm6747.exe' } else { 'sim6747.exe' }
            $runArgs = if ($vm) { @('--debug') + @(Get-ChildItem -Filter *.s | ForEach-Object { $_.Name }) + @(Get-ChildItem -Filter *.asm | ForEach-Object { $_.Name }) }
                       else { @('--run', '--debug', "$name.out") }

            $t = [Diagnostics.Stopwatch]::StartNew()
            # the commands from a file of bytes, as a shell's `<` gives them (a writer on the process's input would begin with a
            # byte-order mark, and the first command with it)
            [IO.File]::WriteAllText((Join-Path $dir 'session.in'), (($commands -join "`n") + "`n"), [Text.Encoding]::ASCII)
            $p = Start-Process -FilePath (Join-Path $Bin $machine) -ArgumentList $runArgs -WorkingDirectory $dir `
                 -RedirectStandardInput (Join-Path $dir 'session.in') -RedirectStandardOutput (Join-Path $dir 'session.out') `
                 -RedirectStandardError (Join-Path $dir 'session.err') -NoNewWindow -PassThru
            $ended = $p.WaitForExit($limit * 1000)
            if (-not $ended) { $p.Kill(); $p.WaitForExit() }      # this session's own process, and no other
            $text = [IO.File]::ReadAllText((Join-Path $dir 'session.out'))
        } finally { Pop-Location }
        $said = ([regex]::Replace($text.Replace("`r`n", "`n"), '0x[0-9a-fA-F]{8}', '0x........'))
        # a breakpoint's address is written short (vm6747's code begins at 0x1000)
        $said = [regex]::Replace($said, '(?m)^(Breakpoint \d+ at )0x[0-9a-fA-F]+', '${1}0x........')
        # the run-time's sources are named where rts6xd.lib was built: <repo> for that checkout
        $said = [regex]::Replace($said, '[A-Za-z]:\\[^\n]*?\\(?=toolchain\\TI\\RTS6x\\)', '<repo>\')
        [IO.File]::WriteAllText((Join-Path $work "$name.said"), $said)
        $checkFile = [IO.Path]::ChangeExtension($cmds.FullName, '.check')
        if (-not $ended) {
            $wrong = "NOT ENDED in $limit s - stopped; it had said:`n" + ((($said -split "`n") | Select-Object -Last 6 | ForEach-Object { "    $_" }) -join "`n")
        } elseif (Test-Path $checkFile) {
            $wrong = Check ($said -split "`n") $checkFile
            if ($wrong) { $wrong = "not as $name.check asks - $wrong" }
        } else {
            $want = ([IO.File]::ReadAllText([IO.Path]::ChangeExtension($cmds.FullName, '.expected'))).Replace("`r`n", "`n")
            $wrong = ''
            if ($said -cne $want) {
                $wrong = "DIFFERS from $name.expected`n" + ((Compare-Object ($want -split "`n") ($said -split "`n") | Select-Object -First 8 | ForEach-Object { "    $($_.SideIndicator) $($_.InputObject)" }) -join "`n")
            }
        }
        if ($wrong -and $why) { $known++; "${name}: known failing ($why) - $(($wrong -split "`n")[0])" }
        elseif ($wrong) { $failed++; "${name}: $wrong" }
        elseif ($why) { $failed++; "${name}: NOW AS EXPECTED - take its known-failing line out of $($cmds.Name)" }
        else { "{0}: as expected ({1:N1} s)" -f $name, $t.Elapsed.TotalSeconds }
    } catch {
        $failed++
        "${name}: $($_.Exception.Message.Split("`n")[0..3] -join ' | ')"
    }
}
"$($ran - $failed - $known) of $ran sessions as expected$(if ($known) { ", $known known failing (faults not yet mended)" }); what each said: $work\<name>.said"
exit $(if ($failed -gt 0) { 1 } else { 0 })
