// summary.inc (2026-12-03): the tab's "Active settings" list: each setting in effect, what it changes in the picture and speed, and why it was picked.
// Drawn at the end of the OptiScaler tab from the values the last frame recorded (sizes() / dispatch). One short line per item; the
// explanation is in each line's tooltip (the plugin API has no wrapped text).
static void sumLine(const OptiPluginApi* a, const char* line, const char* tip, bool dim = false) { if (dim) a->TextDisabled(line); else a->Text(line); if (tip && *tip) tipW(a, tip); }
static void drawSummary(const OptiPluginApi* a) {
    a->Section("Active settings");
    char l[200]; const int lite = gLite.load(); const unsigned st = gSt.load(); const bool up = st & 1, natv = st & 2, pt = st & 4, big = st & 8, h10 = st & 16;
    if (lite < 0 || !gOutW.load()) { sumLine(a, "Nothing yet: the summary appears with the first upscaled frame.", nullptr, true); return; }
    const char* why = gWhy.load();
    if (gOther[0]) { sumLine(a, "Nothing from this beta: the FSR version OptiScaler selected runs (see Status).", "OptiScaler's FFX Upscaler version setting picks another FSR version, so this beta passes every frame to it unchanged.", false); return; }
    if (!gOwn || *why) { sumLine(a, "Nothing: our exact DLL draws this picture, identical to AMD's and faster than AMD's own DLL (see Status for why).", "When Mode is Exact, or a size or option they were not tested for is in use, our exact DLL runs instead: the picture is identical to AMD's.", false); return; }
    sumLine(a, "Lossy: the picture is not AMD's. Each line below is one difference.", nullptr, true);
    // model
    sumLine(a, lite == 1 ? "Model: FSR 4.1.2 Lite (default)" : "Model: FSR 4.1.2 Full (set by you)", lite == 1 ? "AMD's smaller network. The default because it is the faster one; slightly softer than 4.1.2 Full." : "AMD's larger network: slower than Lite, closer to AMD's full picture.");
    // network grid
    const float dv = gDivNow.load(); const bool gset = gGrid.load() >= 2.f;
    if (up) sumLine(a, "Network grid: the render size (Ultra Performance)", "At Ultra Performance the network already runs at the render size, as in AMD's; the grid setting is not used here.");
    else {
        const char* how = gset ? "set by you" : natv ? "automatic: native AA uses / 2.5" : lite == 0 ? "automatic: / 3 for 4.1.2 Full" : gOutW.load() <= 1920 ? "automatic: / 2.75 at 1080p and below" : "automatic: / 3 above 1080p";
        snprintf(l, sizeof l, "Network grid: output / %.2f (%ux%u), %s%s", (double)dv, gNetW.load(), gNetH.load(), how, big ? ", coarser above 4K" : "");
        sumLine(a, l, "The biggest change: the network reads the picture on this coarser grid instead of AMD's, so it does less work. Faster; fine detail is a little softer. A smaller number is closer to AMD's picture and slower. The automatic values are the ones that passed the picture checks on game clips. Above 4K the grid is made coarser so it fits the network's buffers.");
    }
    // filter width
    if (!up) { const bool wset = gKu.load() >= 0.5f; snprintf(l, sizeof l, "Filter width: %.2f, %s", (double)gKuNow.load(), wset ? "set by you" : gKuNow.load() > 1.3f ? "automatic: wider on coarser grids" : "automatic");
        sumLine(a, l, "How wide the final filter reads around each output pixel. Higher is crisper, with more specks. Automatic: 1.2, or 1.35 on grids coarser than / 3 and for Lite at / 3 at 1080p and below, where the wider filter tested better."); }
    // frame skip
    const int sk = gSkip.load();
    if (sk <= 0) sumLine(a, "Frame skip: off (default)", "Every frame runs the network.");
    else if (up && !UPSKIP) { snprintf(l, sizeof l, "Frame skip: %s set, but not used at Ultra Performance", sk == 4 ? "1 in 4" : sk == 3 ? "1 in 3" : "every other frame"); sumLine(a, l, "At Ultra Performance every frame runs the network: skipping was not tested there."); }
    else { snprintf(l, sizeof l, "Frame skip: %s (set by you)", sk == 4 ? "1 in 4" : sk == 3 ? "1 in 3" : "every other frame");
        sumLine(a, l, "On skipped frames the network does not run: the last result is moved along the game's motion vectors. Faster, but faint outlines (ghosting) can show next to moving objects, more at low frame rates. Where a moving object uncovers background, a skipped frame starts that area fresh instead of reusing the old picture (fewer outlines than in the first beta). On the test clips 1 in 4 missed the dark-speck bar by 4%; 1 in 3 and every other frame by more. Where something bright appears that the old picture does not have (a light or particle without motion vectors), a skipped frame takes up to half of the new frame there (on the test clips +0.07 to +0.12 dB, most on moving lights). At Ultra Performance skipped frames get the same ghost protection; 1 in 4 cost Lite less there than at Balanced (about 0.8 dB vs 1.0 at 4K)."); }
    // skipped-frame rules (2026-12-03)
    if (sk > 0) { const bool lt = st & 64; const int rs = gRules.load(); snprintf(l, sizeof l, "Skipped-frame rules: %s, %s", lt ? "Light" : "Full", rs == 1 || rs == 2 ? "set by you" : (st & 32) ? "automatic: integrated GPU" : "automatic: dedicated GPU");
        sumLine(a, l, lt ? "Only the ghost fix runs on skipped frames, so skipping saves more time on small GPUs; small bright particles are handled a little less well on skipped frames." : "Both picture rules run on skipped frames (ghost fix, particle rule): the best skipped-frame picture, at some time cost on every skipped frame."); }
    // native AA
    if (natv) sumLine(a, "Native AA: render size = output size", "Lossy, with the network grid at output / 2.5. It only runs with frame skip on: without skipping the exact DLL is as fast, so the exact DLL runs instead.");
    // fast history
    if (!gFastHist.load()) sumLine(a, "Fast history: off (set by you)", "The history picture is kept at 16 bits, as in AMD's.");
    else if (h10) sumLine(a, "Fast history: on (default)", lite == 1 ? "The history picture is kept in 10 bits instead of 16: less memory traffic, about 6% faster at 1440p and 4K on an RX 7800 XT, about 1% at 1080p (meant for integrated GPUs, not yet measured on one). Picture on the test clips: about 0.03 dB lower on average, up to 0.15 dB in very dark scenes and 0.37 dB there with sharpening on." : "The history picture is kept in 10 bits instead of 16: less memory traffic, about 4.5% faster at 1440p and 4K on an RX 7800 XT, under 1% at 1080p (meant for integrated GPUs, not yet measured on one). Picture on the test clips: about 0.03 to 0.04 dB lower on average, up to 0.15 dB in very dark scenes and 0.27 dB there with sharpening on.");
    else sumLine(a, "Fast history: on (takes effect from the next frame)", nullptr);
    // tone mapping once
    if (pt) sumLine(a, "Tone mapping: once, at render size (automatic at 1440p and below)", "A speed step: the render's colors are tone-mapped once before the final pass instead of at every filter tap. The picture stays within the checks' tolerance.");
    // sharpening
    sumLine(a, gSharp.load() ? "Sharpening: on (the game's setting)" : "Sharpening: off (the game's setting)", "AMD's sharpening pass, run on this beta's picture. The game decides whether it runs." , true);
}
