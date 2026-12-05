FSR 4.1.1 timing kit for Windows (EXPERIMENTAL)
===============================================

Experimental: reports from Windows PCs are in from more than twenty graphics chips so far. If it
fails or shows something odd on your PC, that is exactly the report the project needs.

Times FSR 4.1.1 the way a game runs it, with AMD's own shaders and with this project's DLLs, on
your graphics card. No game and no OptiScaler are needed, and nothing is installed or changed.
https://github.com/zgauthier2000/fsr4-shader-performance-overrides#readme

The DLLs in this kit are for timing in this kit only, not for use in games: they are not checked
or supported there, and the test builds can show a wrong picture in a game. For games, use the
builds from a release: https://github.com/zgauthier2000/fsr4-shader-performance-overrides/releases

How to run it
  1. Unpack the whole folder somewhere (not inside the zip viewer). The DLLs come packed in
     dlls.pack.zst: the program takes out each one when it times it and replaces it with the next,
     so only one DLL (about 40 MB) is on disk at a time, and none when it has finished.
  2. Close games, browsers and video players. For the best results, run it with the CPU and graphics
     in performance mode: a laptop plugged in, not on battery, battery saver or a power-saving mode.
  3. Double-click fsr4time.exe. It takes about 15 minutes (a slow or integrated graphics chip up to
     about 25; a Steam Deck about 1 to 1.5 hours and a Radeon 780M about 40 minutes, since one round
     takes that long there). It times only the builds made for your kind of graphics, so each gets
     more rounds.
     Leave the PC alone while it runs: the header at the top of the window says so the whole time.
  4. At the end it shows a summary, saves it as results-<time>.txt in this folder, and asks
     whether to send it to the project. Only two files are sent, in one short message: the summary
     you see, and results-raw.txt (in the same folder, so you can read it first): each run's time
     and picture fingerprint, from which the summary is made. If you send it, you can also type
     a name or nickname for the project's thank-you page; that is optional, and it is published
     there only if you type one. Each summary has a report ID (eight letters and digits); if you
     write to the project about a run, please mention it.

Windows will warn about an unknown program, because the file is not signed. The source is in
the project's repository (timing-kit/windows/fsr4time.c) with the command that builds it, and the
checksums are on the download page.

Music while it runs (optional)
  The kit has a small music player, off until you press a key. While the timing runs go:
  - Space: start the music (a random song first), Space again to pause, again to resume.
  - Left / Right arrow: the previous / next song. Songs play on in order and start over after the last.
  - Up / Down arrow: louder / quieter in 5% steps. The music starts at 75% volume.
  The header at the top shows the song playing and these keys. The keys only work during the runs,
  never at the kit's questions. The songs are the .ogg files in the music folder; music.txt there
  says what each one is and who made it. Playing music costs a little processor time but did not
  change the timings in this project's tests; the summary says if music played. New songs can arrive
  like new tests: the kit asks before downloading them. To keep it silent, just don't press Space, or
  start it with --no-music.

New tests without a new kit
  Each time it starts, the kit looks on the project's GitHub page for new tests. If there are any, it
  shows their size and asks before downloading them. They replace the older tests beside the program.
  - This is an ordinary web request, as when you open a page. Nothing about you or your PC is sent.
    Results are only ever sent when you say yes at the end of a run.
  - Everything it uses this way must carry the project's signature, and a download must match the
    checksum in that signed file. Anything else is refused and not run.
  - If a new version of the kit program itself is out, it tells you and gives the link. It doesn't
    replace itself: you download the new kit when you want to.
  - It remembers which tests finished on which graphics card. If you already ran the latest tests on
    this card, it says so and thanks you, and you don't need to run them again.
    Windows keeps that note in %LOCALAPPDATA%\FSR4 timing kit; the Linux kit keeps it in
    ~/.local/share/fsr4-timing-kit. Delete it whenever you like.
  - To turn off looking for new tests, start the program with --no-update, or put an empty file named
    no-update.txt beside it. Without internet it carries on with the tests it already has.

A random number for grouping results
  This kit stores a random number in its settings folder so that results sent from the same PC can be
  grouped. It contains nothing about you or your PC. Delete the folder to get a new one.
  - The folder is %LOCALAPPDATA%\FSR4 timing kit on Windows and ~/.local/share/fsr4-timing-kit in the
    Linux kit (the same folder as the note of finished tests above). The number is in machine-id.txt.
  - It is made from random bits, not from your hardware, and it appears as one line (M|...) in the
    results-raw.txt file you send with a report.

Time per pass (when a test pack asks for it)
  Some test packs ask for a few of their builds to be timed pass by pass: the time of each step of
  the upscaler rather than the whole. The kit then does this once, after its first round, and says
  so on screen ("timing 7 of the tests pass by pass"); the progress bar shows which DLL it is on.
  - It needs no option. Its time comes out of the usual 15 minutes, so there are fewer repeat rounds
    instead; on a slow chip, where one round already fills that time, the run gets longer.
  - It times the Balanced and Performance presets at 1080p, 1440p and 4K (only 1080p and 4K with
    --quick). The lines start with T|; they go in the same report.
  - Older kit versions did this only when started with --passes; that option still works and does
    it straight away.

Time per step (automatic)
  For four of the DLLs (AMD's own shaders, this card's exact build, and the two plain FSR 4.1.2 Lite
  builds), the kit times each step of a few more upscales after the normal timing, at 1080p, 1440p and
  4K. It adds about a minute and does not change the other figures. The lines start with S|.

All-nighter mode (optional)
  If you already ran the latest tests, the kit offers this; fsr4time.exe --all-nighter asks straight away.
  Leave the window open and, until you close it, the kit will:
  - repeat the tests while the PC is idle, until the figures are steady (at most 24 rounds), then leave
    the graphics card alone;
  - look for new tests every 30 minutes, download them and run them by itself. Only signed ones, up to 1 GB;
  - send each result to the project's results channel without asking: the same summary and per-run
    figures as after a normal run, no name. The first goes out after the first round, then one after a
    round about every half hour, so running it for an hour or two still counts. Closing the window
    loses only a round in progress.
  It waits while the PC is in use: processor or graphics card busy, or running on battery (keyboard
  and mouse use does not stop it). A run disturbed that way is dropped and repeated.
  Your agreement lasts for that session: the next start asks again. Finished rounds are kept when you
  close it, and it goes on from there. While rounds are running on Windows, the PC won't go to sleep.
  It can use a lot of power while the rounds run, and none extra once they are done.
  It also times a few builds pass by pass once, after the first round. Those figures go in the same report.

What it does
  For every folder in dlls\ it loads that upscaler DLL through AMD's FidelityFX loader, feeds it
  made-up frames at 1080p, 1440p and 4K output, with two render sizes: the Balanced preset's, and
  Ultra Performance's (a third of the output, marked "UP" in the summary; the UP lines are for that
  mode only and do not describe the lossy DLL in other modes). Each with the picture
  still and with the camera moving. It measures the graphics card's time for each upscale call:
  200 calls after 40 to warm up. On graphics built into processors, such as the Steam Deck's, and in
  all-nighter runs it also times 1280x800 output (the Steam Deck's screen), Balanced only.

  It does this in rounds: all DLLs in name order, then all in reverse order, and so on, for about
  15 minutes. A fast card gets up to eight rounds, a slow one two (one, if a single round takes
  more than ten minutes). More rounds make the figures steadier, and a reading disturbed by
  something else on the PC shows up as a spread between a DLL's runs. Time left over after the
  rounds goes to the DLLs whose runs disagreed by more than 3%: they are timed again. It also
  takes a fingerprint of the picture each DLL produces (its last frame), to show which DLLs give
  the same picture.
  Where a DLL's picture is not the same as AMD's, the summary also says how far it is from it:
  in dB (higher is closer), the share of values more than one step of 255 off on screen, and
  the largest difference. "identical on screen" means the difference is only in rounding that a
  screen does not show. While it runs, the kit keeps AMD's last pictures in pic-*.tmp files here
  (up to a few hundred MB) and deletes them at the end.

  Each DLL runs in a program of its own. If one crashes, or does not finish in time (a driver
  that stops responding), the kit notes it in the summary and goes on with the next one. The time
  limit is three times the longest DLL run that finished on your PC, at least 2 and at most 10
  minutes, so a stuck DLL usually costs only a few minutes. When a test DLL does not finish in
  time, the other test DLLs of the same kind are skipped and listed as not run: they would most
  likely run into the limit too. Same kind: our full-network builds of one flavor (see below),
  the Lite test DLLs (lt...-test), or the Vulkan test DLLs (vk-...-test). AMD's DLLs and the
  reference DLLs always run, and a DLL that did not finish in time is not run again.

  dlls\1-amd-shaders   AMD's DLL with AMD's shaders (only its graphics-card check is lifted, so
                       that it runs on RX 6000 cards and integrated graphics too): the reference
  dlls\d-2-driver-rx6000, d-3-driver-rx7000
                       AMD's own FSR 4.1.2: d-2 its model for Radeon RX 6000 (RDNA2), d-3 its model for
                       Radeon RX 7000 (RDNA3), the shaders of AMD's FSR SDK 2.4.0 game DLL. Both are timed
                       on every graphics. The summary ends with blocks that compare AMD's FSR 4.1.2 models
                       with AMD's FSR 4.1.1 (1-amd-shaders) on your graphics, this release's builds for your
                       graphics with AMD's own FSR 4.1.2 for it (on graphics built into processors with its
                       model for those, the smaller network lt1-reference), and the lt- builds with
                       lt1-reference. AMD's 4.1.2 shaders run here in this kit, not in AMD's own driver.
  dlls\n-exact-<flavor>, n-lossy-<flavor>, n-exact-<flavor>-prev
                       timing-only test builds of this release's exact and lossy DLLs (the files for games are
                       on the release page) for one kind of graphics (flavor r3 = RX 7000,
                       r2 = RX 6000, igpu-r3 / igpu-r2 = built-in RDNA3 / RDNA2 graphics and other cards),
                       and prev, the exact DLL of the release before (dll-2026-10-22). The kit times your
                       own flavor, and on RX 6000 / RX 7000 cards also the other card flavor for comparison.
                       The exact builds give AMD's picture: the r3 and igpu-r3 ones 1-amd-shaders', the r2
                       and igpu-r2 ones d-2-driver-rx6000's. The lossy builds do not, by design.
  dlls\n-lossy-<flavor>-acc
                       test builds of this release's lossy DLLs, not in any release: the same picture as
                       n-lossy-<flavor> byte for byte, with their network steps written so that AMD's Windows
                       driver needs fewer instructions for them. The kit is looking for how much faster they are.
  dlls\vk-amd-412-reference, vk-exact-r3-test
                       FSR 4 for Vulkan games: AMD's FSR 4.1.2 Vulkan DLL from its FidelityFX SDK 2.4.0 (vk-amd)
                       and a test build of it with this project's faster exact network steps, the same picture
                       byte for byte (vk-exact), not in any release. They are timed through Vulkan (Vulkan 1.3
                       needed), on RX 6000 / RX 7000 cards and the built-in graphics of the same families only.
  dlls\lt1-reference, lt6-test, lt14-test, lt15-test
                       the smaller FSR 4 network, FSR 4.1.2 Lite: plain Lite (lt1), this release's
                       4.1.2l-exact (lt6, Lite's picture exactly) and 4.1.2l-lossy (lt14, its form for RX 7000
                       and other graphics; lt15, its form for RX 6000 and older built-in graphics, the same
                       picture as lt14). lt14 and lt15 are also timed a second time with the graphics card's
                       caches emptied before every frame, as a game's own drawing would leave them (lines
                       marked @busy; the copying that empties them is not counted in the time).
  dlls\lt17-test, lt18-test, lt19-test, lt20-test, lt22-test, lt30-test, lt31-test, lt36-test
                       seven test builds of 4.1.2l-exact, not in any release: faster code, the same picture as
                       lt6 at the sizes this kit runs (the picture lines show it). lt19 and lt20 are lt17 with
                       fewer memory writes; lt22 is lt20 with its first network step rearranged; lt30 is lt20
                       sharing color samples between pixels; lt31 is lt20 keeping them in shared memory; lt36 is
                       lt31 with some results written earlier. On RX 6000 the kit is looking for how much
                       faster they are than lt6.
  dlls\lt32-test, lt33-test, lt34-test, lt35-test, lt37-test
                       five test builds of 4.1.2l-lossy, not in any release: lt33 is lt14 with faster code,
                       lt32 is lt33 keeping color samples in shared memory; lt34 and lt35 are forms of lt33 for
                       RX 6000 that also keep finished pixels in shared memory, lt34 with the color samples too.
                       Those four give the same picture as lt33. lt37 is lt33 updating half of the screen's
                       512-pixel squares each frame, instead of the whole screen every other frame. Its picture
                       differs from lt33's and can differ a little between runs, and it uses more graphics
                       memory: both expected in this test.
  dlls\lt41-test
                       a measuring build of lt37's method, never for a game or a release: it runs the step after
                       the network on whole frames. Its picture differs from lt33's and can differ between runs:
                       expected in this test.
  dlls\lt50-test, lt52-test, lt53-test, lt57-test, lt58-test
                       measuring builds of lt37's method, never for a game or a release. lt50 uses one square as
                       large as the screen; lt52 adds a 512 px column at the left edge that takes turns with the
                       rest of the screen, in the step after the network; lt53 the same in the network; lt57 and
                       lt58 use the narrowest possible column. Their pictures differ from lt33's and can differ
                       between runs: expected in this test.
  dlls\lt68-test, lt69-test, lt82-test, lt87-test to lt98-test
                       more measuring builds, never for a game or a release. lt68, lt69 and lt87 to lt98 come in
                       pairs that switch parts on or off: one square as large as the screen, then a column. lt82 is
                       lt37's method with those parts off. Their pictures are not meant to look right: expected in
                       this test.
  dlls\lt99-test, lt100-test, lt101-test
                       test builds of lt37's method, not in any release: lt99 is the base, lt100 adds shared color
                       samples, lt101 also rearranges stores. Their pictures differ from lt33's and can differ
                       between runs: expected in this test.
  dlls\lt102-test, lt103-test, lt104-test
                       test builds of 4.1.2l-lossy, not in any release, with the same picture as lt86: lt102 changes
                       how pixels are grouped in the step before the network, lt103 uses integer maths in more of
                       the step after it, lt104 does both.
  dlls\lt143-test, lt144-test
                       test builds of 4.1.2l-lossy, not in any release: lt143 is the RX 7000 archive's DLL,
                       lt144 the other archives', each with one memory location moved so that it no longer
                       overlaps the network's output (the cause of a flickering band at the top of the screen
                       in one report). Same picture on this project's test machine; the kit compares their speed
                       and picture with lt131 / lt129.
  dlls\n-lossy-<flavor>-n16
                       test builds of this release's lossy DLLs, not in any release: one more rule for skipped
                       frames (bright moving lights). Their picture differs from n-lossy-<flavor>'s: expected in
                       this test. The kit compares their speed with n-lossy-<flavor>.
  Tests that arrived in test packs between kit versions are described in the note the kit showed
  before downloading each pack; not all of them are listed here.
  dlls\lt121-test to lt127-test
                       test builds of 4.1.2l, not in any release, with faster code: lt121 and lt122 have lt119's
                       picture, lt123 and lt124 have lt120's. lt125 is lt118 with more of the same changes, and lt126
                       and lt127 have lt125's picture (its picture can differ a little between runs: expected in
                       this test).
  dlls\lt119-test, lt120-test
                       test builds of 4.1.2l, not in any release, with faster code: lt119 has lt30's picture, lt120
                       has lt34's.
  dlls\lt115-test, lt116-test, lt117-test, lt118-test
                       test builds of 4.1.2l, not in any release, with faster code: lt115 has lt20's picture, lt116
                       has lt34's, lt117 has lt113's, and lt118 is lt101 with the same changes (its picture can
                       differ a little between runs: expected in this test).
  dlls\lt113-test, lt114-test
                       two more measuring builds, never for a game or a release: they separate parts of what
                       still costs time in lt101. Their pictures are not meant to look right: expected in this test.
  dlls\lt105-test to lt112-test
                       more measuring builds of lt37's method, never for a game or a release: they look at what
                       still costs time in lt101. Their pictures are not meant to look right: expected in this test.
  dlls\lt83-test, lt84-test, lt85-test, lt86-test
                       test builds of 4.1.2l-lossy, not in any release: lt83 rounds differently in the network,
                       lt84 reads the history in one step instead of nine, lt85 does both. Their pictures differ
                       from lt33's: expected in this test. lt86 is their reference, with lt33's picture.
  dlls\lt25-test, lt26-test, lt27-test, lt28-test, lt29-test
                       five measuring builds, deliberately SLOWER than the others and never for a game or a
                       release: each runs one step twice (lt25 the step before the network, lt26, lt27, lt28 its
                       three steps, lt29 the step after it), with the same picture. The extra time shows how
                       long that step takes on your card.
  Apart from lt17 to lt112, these are the DLLs of release dll-2026-10-29, with their real weights: the
  picture lines show whether each gives the picture it should.

  To time another FSR 4.1.1 DLL as well, and to see whether it gives the same picture as one of
  these, make a folder dlls\ next to fsr4time.exe, a folder for the DLL in it, and put its amd_fidelityfx_upscaler_dx12.dll there. For
  example, if you have the community's 4.1.1b file itself (the kit does not include it), put it
  in dlls\7-411b. The summary then has a line for it at every size, with its time and with
  which of the DLLs above, if any, gives the same picture.

  The DLL does not have to be FSR 4.1.1: any upscaler DLL that offers an FSR 4 version on your
  card is timed, and one that offers several (variants of the model for different kinds of
  graphics chip, for instance) gets a block of lines for each of them.

Reading the summary
  The numbers are milliseconds of graphics-card time per upscaled frame; lower is better. Each
  is the mean of that DLL's runs (one per round, and any run it got when timed again), and where
  they spread by more than 3% the smallest and largest are given in square brackets: treat such a
  line with caution. The percentage compares with the first DLL. For a lossy DLL the two numbers in brackets are a frame that runs
  FSR 4's model and a frame that skips it.

  After each run comes the picture's fingerprint. "= 1-amd-shaders" after it means the
  output was the same as that DLL's, byte for byte; "(differs from those above)" means no DLL
  before it gave that picture. A lossy DLL always differs, as it should. On an RDNA2 chip under
  Windows the exact DLLs may differ from 1-amd-shaders (earlier kits found that); that is worth
  sending too.

  A DLL should give the same picture in all of its runs. Where it does not, the line says
  "NOT the same picture in all its runs" and, since kit 2026-10-12.3, how different: how many
  16x16-pixel blocks of the picture differ, the area they lie in, and the largest shift of a
  block's mean value. That is a finding worth sending.

  At the end of the summary, "drift check" compares the reference DLL's first run with its last:
  if they differ by more than 3% the card's speed changed during the test (heat, power or clock
  limits, or something running in the background), and the summary says NOISY. Such a report is
  still welcome; it is read with that in mind. The block after it compares the builds made for
  your graphics with AMD's own FSR 4.1.2 for it (negative = faster than AMD's).

  These are made-up frames. A game's numbers will differ somewhat; what OptiScaler's overlay
  shows in a game is the real thing, and the kit asks for it at the end if you have it.

Options (from a command prompt in this folder)
  fsr4time.exe --quick           1080p and 4K only (and 1280x800 where it runs)
  fsr4time.exe --all-presets     also the Quality and Performance presets' render sizes: twelve sizes
                                 instead of six, so the rounds get about 30 minutes (lines marked "Q"
                                 and "P"; no mark = Balanced)
  fsr4time.exe --once            one round only (a few minutes)
  fsr4time.exe --minutes 8       let the rounds take about 8 minutes instead of 15
  fsr4time.exe --no-questions    no questions at the end, nothing is sent
  fsr4time.exe --passes          time the test pack's listed builds pass by pass first (see above)

Other graphics cards
  The kit is not limited to Radeon. FSR 4.1.1 should run on any graphics chip whose driver supports
  DirectX 12 with Shader Model 6.6. If you have a GeForce, an Intel Arc or Intel integrated
  graphics, or an older Radeon, please run it too:
  these DLLs were made for Radeon chips, nobody has measured them elsewhere yet, and your result
  shows whether they help there and whether the exact DLL still gives AMD's picture.

Windows 10
  Windows 10's own DirectX 12 runtime offers shader model 6.5, and FSR 4 needs 6.6: on such PCs every
  DLL, AMD's own included, crashed inside the runtime. Games bring a newer runtime of their own
  (Microsoft's DirectX 12 Agility SDK); the kit can do the same:
  - when Windows' runtime offers less than shader model 6.6, the kit offers to fetch Microsoft's
    runtime (D3D12Core.dll, a 22 MB download from Microsoft's package on nuget.org) into the folder
    D3D12 here. The runtime is Microsoft's file, under Microsoft's license; the kit does not carry it.
    The kit checks the file, then runs the DLLs with win10-helper.exe, the same program set up to use
    that runtime.
  - by hand: from Microsoft.Direct3D.D3D12 version 1.615.1 on nuget.org, the file
    build/native/bin/x64/D3D12Core.dll goes into a folder D3D12 next to fsr4time.exe.
  - win10-helper.exe is the kit's helper for this: do not start it yourself (opened by hand it only
    says so). It is used only on such PCs; where Windows' runtime offers 6.6 or more (Windows 11),
    nothing changes.
  The summary's GPU line says which DirectX 12 runtime was used ("from the kit" or "built in") and the
  highest shader model the card offers. Reports from Windows 10 are welcome, crashes included.

Not for Radeon RX 9000 cards: they run a different FSR 4.

The DLLs are modified versions of AMD's; see NOTICE.md. The program is licensed under the GNU
GPL v2 or later.
