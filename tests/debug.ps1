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
    ! <regex>    exactly one line of what it said on standard error matches (sim6747 1.16's warnings, said once)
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
    d6-entry, d6-entry-c90  sim6747 1.14 (debug finding 6, its C6747 half; WP2.5's Windows reproducers,
                 sources\d6-entry*): a breakpoint on a one-line function's line - Rect::area(), twice(), area() -
                 stops after the prologue, where the parameters are stored: *this = {id = 1, w = 4.5, h = 2},
                 v = 9. 1.13 stopped on the entry: v = -1055840672, *this all zeros.
    d10-timer, d10-loops  c90 1.24 and cpp11 2.8 (debug finding 10): a loop's back edge has a row of its own,
                 the body's closing brace (or the loop's line), and a function's closing brace has one: in the
                 timer example, next goes 53, 54, 53 while seen is 0 (1.23 went 53, 54, 56, the if's body);
                 in sources\d10-loops (the audit's t7) 9, 10, 11, 15, as on Windows, a do loop's } while, and
                 the function's }. Since 1.24 a step also stops on a function's }, so interrupt-return's steps
                 and interrupt-step-vm's nexts were written again.
    d11-globals, d11-globals-cpp  c90 1.24, cpp11 2.8 and sim6747 1.14 (debug finding 11, the audit's t1): the
                 program's own objects - extern, file static, function static, in a namespace, a static member -
                 have tags (DW_TAG_variable at DW_OP_addr) and print as on Windows: counter, hidden, ratio, name,
                 origin, table, geo::depth. 1.13 said No symbol "counter" in current context.
    d8-break, d8-break-next  sim6747 1.15 and vm6747 1.10 (debug finding 8, Break All; WP2.8): sources\d8-break
                 spins until a debugger sets its stop. An `interrupt` line 2.5 s into a continue - and into a next
                 over the call - stops it as gdb does: "Program received signal SIGINT, Interrupt.", in spin, the
                 backtrace spin and main, turns counted; set var stop = 1 (and finish, next) and it ends normally.
                 1.14 never looked at its input while the program ran: the session ran out of time.
    d8-break-stray  an `interrupt` while the program is stopped - before run, at a breakpoint - does nothing: the
                 nexts and the continue after it run on, with no SIGINT (the loop bounded by a replace: line).
    d15-target, d15-timer, d15-stack  sim6747 1.16 and vm6747 1.11 (debug finding 15, WP3.1): sources\d15-target
                 writes UART2's THR three times - said once on standard error, "UART2 (0x01d0d000) is not modelled";
                 info registers lists CSR, IER, IFR, ISTP, IRP, NRP, AMR and TSC after pc, $IER is a value, $CSR
                 cannot be set; x/4xw, x/4dw, x/2dh, x/8xb, x/4uw, x/s, x/3c, x/2ow, x/1tw and x/2dg print as gdb's
                 (1.15 printed bytes for all of them). In the timer example x/1dw 0x01C20010 reads TIM12 counting,
                 0, 29, 64 (1.15 read plain memory: 0 always). sources\d15-stack recurses without end: with .stack
                 at the bottom of the SDRAM (toolchain.json's ti-link.cmd) it stops with SIGSEGV, "stack overflow
                 below RAM", where before the stack ran on down into the sections under it.
    d16-shell, d16-finish  sim6747 1.16 and vm6747 1.11 (debug finding 16, WP3.1): sources\d16-shell's functions
                 named as c++filt names them - bump(int&), twice(int), Rect::area() const, rts6x::Startup::run()
                 (1.15: _Z4bumpRi ...); the reference r shown as the int it refers to, whatis r "int &"; v and s,
                 cpp11's std::vector<int> and std::string, as {3, 8, 5} and "hello", v[1] and s[1] elements; a next
                 or finish out of main says "main returned 7" and the program runs to its end (1.15 stopped in
                 Startup.cpp, the run-time's source). The sessions written before 1.16 name C++ functions so too.
    d17-expr, d17-cond  sim6747 1.17 and vm6747 1.12 (debug finding 17, WP3.3): sources\d17-expr's Watch
                 expressions by common\debug\Expr.cpp - alice.balance + 1 is 101.5, a == 25 is 1,
                 sizeof(struct account) 32, (char)x 65 'A', with whatis's types, members through a pointer, the
                 logic, casts and gdb's words for what cannot be evaluated (1.16: "There is no member named that",
                 No symbol "sizeof"). `break main.c:22 if i == 7` stops once, with i 7 and total 21, and the
                 program ends (1.16: Function "main.c:22 if i == 7" not defined, and the program ran to its end);
                 info breakpoints says "stop only if"; a condition that does not parse sets nothing; condition 1
                 i == 8 changes it, condition 1 takes it away.
    <name>-vm    the same sessions on vm6747 1.8 (1.9 for d6, d10 and d11, 1.10 for d8, 1.11 for d15 and d16, 1.12
                 for d17), the shell's other machine.
  A line `# wait <ms>` among the commands makes the session's input a pipe instead of a file: the commands go down
  it one by one, and that line is a pause before the next, so that one comes while the program runs.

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
function Check([string[]]$said, [string]$file, [string[]]$err) {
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
        } elseif ($p -match '^!\s(.*)$') {
            $re = $Matches[1]
            $n = @($err | Where-Object { $_ -match $re }).Count
            if ($n -ne 1) { return "said $n times on standard error, not once: $re" }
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
        @('--rom_model', '--stack_size=0x100000', '--heap_size=0x1000000', '--args=0x1000', 'MEMORY', '{', '    STACK : origin = 0xC0000000, length = 0x01000000', '    RAM   : origin = 0xC1000000, length = 0x03000000', '}',
          'SECTIONS', '{', '    .stack       > STACK', '    .text        > RAM', '    .const       > RAM', '    .data        > RAM', '    .bss         > RAM',
          '    .far         > RAM', '    .fardata     > RAM', '    .neardata    > RAM', '    .rodata      > RAM', '    .cinit       > RAM',
          '    .init_array  > RAM', '    .switch      > RAM', '    .cio         > RAM', '    .sysmem      > RAM',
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
            if (@($commands | Where-Object { $_ -match '^#\s*wait\s+\d+' }).Count) {
                # the commands down a pipe, one by one, with the pauses between them (Break All's sessions): bytes written
                # to the pipe itself, not through the process's writer, which would begin with a byte-order mark
                $psi = New-Object Diagnostics.ProcessStartInfo (Join-Path $Bin $machine), (($runArgs | ForEach-Object { "`"$_`"" }) -join ' ')
                $psi.WorkingDirectory = $dir; $psi.UseShellExecute = $false
                $psi.RedirectStandardInput = $true; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
                $psi.StandardOutputEncoding = [Text.Encoding]::UTF8; $psi.StandardErrorEncoding = [Text.Encoding]::UTF8
                $p = [Diagnostics.Process]::Start($psi)
                $outRead = $p.StandardOutput.ReadToEndAsync(); $errRead = $p.StandardError.ReadToEndAsync()
                $pipe = $p.StandardInput.BaseStream
                try {
                    foreach ($c in $commands) {
                        if ($c -match '^#\s*wait\s+(\d+)') { Start-Sleep -Milliseconds ([int]$Matches[1]); continue }
                        $bytes = [Text.Encoding]::ASCII.GetBytes($c + "`n"); $pipe.Write($bytes, 0, $bytes.Length); $pipe.Flush()
                    }
                    $pipe.Close()
                } catch { }     # the session ended early, and its pipe with it
                $ended = $p.WaitForExit($limit * 1000)
                if (-not $ended) { $p.Kill() }      # this session's own process, and no other
                $p.WaitForExit()
                $text = $outRead.Result
                [IO.File]::WriteAllText((Join-Path $dir 'session.out'), $text)
                [IO.File]::WriteAllText((Join-Path $dir 'session.err'), $errRead.Result)
            } else {
                # the commands from a file of bytes, as a shell's `<` gives them (a writer on the process's input would begin with a
                # byte-order mark, and the first command with it)
                [IO.File]::WriteAllText((Join-Path $dir 'session.in'), (($commands -join "`n") + "`n"), [Text.Encoding]::ASCII)
                $p = Start-Process -FilePath (Join-Path $Bin $machine) -ArgumentList $runArgs -WorkingDirectory $dir `
                     -RedirectStandardInput (Join-Path $dir 'session.in') -RedirectStandardOutput (Join-Path $dir 'session.out') `
                     -RedirectStandardError (Join-Path $dir 'session.err') -NoNewWindow -PassThru
                $ended = $p.WaitForExit($limit * 1000)
                if (-not $ended) { $p.Kill(); $p.WaitForExit() }      # this session's own process, and no other
                $text = [IO.File]::ReadAllText((Join-Path $dir 'session.out'))
            }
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
            $errText = if (Test-Path (Join-Path $dir 'session.err')) { [IO.File]::ReadAllText((Join-Path $dir 'session.err')) } else { '' }
            $wrong = Check ($said -split "`n") $checkFile ($errText.Replace("`r`n", "`n") -split "`n")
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
