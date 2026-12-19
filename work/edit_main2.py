p='main.cpp'
s=open(p,encoding='utf-8').read()
def rep(old,new):
    global s
    assert s.count(old)==1, old[:70]
    s=s.replace(old,new)

rep('''    std::error_code ec;
    clearFigSwitches();
    kessen2::wide2d::setEnabled(false); // K2's HUD rectangles: not for K1
    if (opt.iso.empty()''','''    std::error_code ec;
    clearFigSwitches();
    kessen2::wide2d::setEnabled(false); // K2's HUD rectangles: not for K1

    // ---- item 4: the player-facing wrapper. Everything here is skipped by a test run (--seconds / --input / --replay). ----
    const bool testRun = opt.seconds > 0 || kessen2::hasInputScript() || opt.replay;
    const bool playerStart = !testRun && !opt.findDisc && opt.importCard.empty() &&
                             (argc == 1 || opt.launcher != -1 || opt.updateFlag);
    kessen2::Settings wrapperSettings;
    bool settingsApplied = false;
    const auto startFailed = [&](const std::string &why, int code) -> int
    {
        std::cerr << "[kessen1] " << why << std::endl;
        if (playerStart)
        {
            std::error_code e2;
            std::filesystem::create_directories(kessen2::exeDir() / "logs", e2);
            if (std::ofstream f(kessen2::exeDir() / "logs" / "start-error.txt", std::ios::trunc); f)
                f << why << "\\n";
            kessen2::showMessage("Kessen I PC could not start:\\n\\n" + why, true);
        }
        return code;
    };
    // The card folder is mc0 beside the boot ELF, where the runtime has it (default elf: <exe>\\game\\disc\\SLUS_200.98).
    if (!opt.elfGiven && (playerStart || opt.findDisc || !opt.importCard.empty()))
        opt.elf = kessen2::exeDir() / "game" / "disc" / "SLUS_200.98";
    if (!opt.importCard.empty())
    {
        kessen2::ImportOptions io;
        io.overwrite = opt.overwriteSave;
        io.backupRoot = kessen2::exeDir() / "backups";
        std::string message, error;
        if (kessen2::importCard(opt.importCard, std::filesystem::absolute(opt.elf).parent_path() / "mc0", io, message, error))
        {
            std::cout << message << std::endl;
            return 0;
        }
        std::cout << "Import failed: " << error << std::endl;
        return 1;
    }
    if (playerStart && kessen2::winStdoutIsConsole())
        kessen2::winRedirectLog(kessen2::exeDir() / "logs" / "kessen1.log");
    if (playerStart || opt.findDisc)
    {
        std::string why;
        if (opt.isoGiven)
        {
            if (!kessen2::checkUsDisc(opt.iso, why))
                return startFailed("The disc image " + u8(opt.iso) + " cannot be used: " + why + ".", 21);
        }
        else
        {
            std::filesystem::path found;
            std::string how, message;
            std::vector<std::string> notes;
            const bool ok = kessen2::findDisc(kessen2::readRememberedIso(), found, how, notes);
            for (const std::string &n : notes)
                std::cout << "[kessen1] " << n << std::endl;
            if (ok)
            {
                opt.iso = found;
                std::cout << "[kessen1] disc image (" << how << "): " << u8(found) << std::endl;
            }
            else if (kessen2::askForDisc(found, message))
            {
                opt.iso = found;
                kessen2::Settings st = kessen2::loadSettings();
                st.iso = u8(std::filesystem::absolute(found, ec));
                const bool saved = kessen2::saveSettings(st);
                std::cout << "[kessen1] disc image (chosen" << (saved ? ", remembered" : ", NOT remembered: kessen1.ini cannot be written")
                          << "): " << u8(found) << std::endl;
            }
            else
                return startFailed(message + (playerStart ? " Start it again and choose your disc image, or start it with --iso <disc.iso>, "
                                                             "or put your US disc image (.iso) beside kessen1.exe."
                                                           : ""),
                                   21);
        }
        if (opt.findDisc)
        {
            std::cout << "disc " << u8(opt.iso) << std::endl;
            return 0;
        }
    }
    if (playerStart && !opt.elfGiven)
    {
        // First start: the boot ELF, SYSTEM.CNF and the IOP modules come from the player's own disc (game data stays local).
        const std::filesystem::path folder = opt.elf.parent_path();
        std::error_code e3;
        const std::string marker = "image_size=" + std::to_string(std::filesystem::file_size(opt.iso, e3)) + "\\n";
        std::string have;
        if (std::ifstream m(folder / "extracted.ok", std::ios::binary); m)
            have.assign(std::istreambuf_iterator<char>(m), std::istreambuf_iterator<char>());
        if (!std::filesystem::is_regular_file(opt.elf, e3) || have != marker)
        {
            std::cout << "[kessen1] extracting the boot program and IOP modules from the disc to " << u8(folder) << std::endl;
            std::string err, warn;
            if (!kessen2::extractBootElf(opt.iso, opt.elf, err, warn))
                return startFailed("The disc could not be read: " + err, 21);
            if (!warn.empty())
                std::cout << "[kessen1] warning: " << warn << std::endl;
        }
    }
    if (playerStart)
    {
        kessen2::Settings st = kessen2::loadSettings();
        kessen2::logSystemInfo();
        kessen2::updaterCleanup();
        if (!opt.checkUpdates.empty())
            st.checkUpdates = opt.checkUpdates == "on";
        if (kessen2::updaterCheckAndApply(st.checkUpdates)) // started the new version: this one ends
            return 0;
        if (opt.launcher == 1 || (opt.launcher == -1 && st.launcher))
        {
            kessen2::setLauncherCardFolder(std::filesystem::absolute(opt.elf).parent_path() / "mc0");
            if (!kessen2::runLauncher(st))
            {
                std::cout << "[kessen1] launcher: quit" << std::endl;
                std::cout.flush();
                return 0;
            }
        }
        if (!opt.cardBackup.empty())
            st.cardBackup = opt.cardBackup == "on";
        wrapperSettings = st;
        opt.player = true;
        if (!opt.spu2Set && st.soundEngine == "pcsx2")
            opt.spu2 = kessen2::Spu2Engine::Pcsx2;
        // Before the runtime starts: its picture and sound settings are read once.
        applyPlayerSettings(st);
        settingsApplied = true;
    }
    // The memory card is copied to backups\\ (newest five kept) before the game can write to it: always in a player start
    // (the setting), in a test run only when --card-backup on is given. There is no restore: it is a safety copy.
    if ((playerStart && wrapperSettings.cardBackup) || (!playerStart && opt.cardBackup == "on"))
        kessen2::backupMemoryCard(std::filesystem::absolute(opt.elf).parent_path() / "mc0");

    if (opt.iso.empty()''')
rep('''        if (opt.player)
            applyPlayerSettings();''','''        if (opt.player && !settingsApplied)
            applyPlayerSettings();''')
open(p,'w',encoding='utf-8').write(s)
