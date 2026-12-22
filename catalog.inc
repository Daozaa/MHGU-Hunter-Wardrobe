static void index_files(void);
static DirItem entries[13][4];
static U total_scanned;
static bool scan_folder(char *path, U depth) {
    U h;
    if (depth >= 13 || total_scanned > 20000 || count >= CAP)
        return false;
    U (*open_dir)(U *, char *, U) = (void *)GU(0x13f0478);
    U (*read_dir)(int64_t *, DirItem *, U, int64_t) = (void *)GU(0x13f0490);
    void (*close_dir)(U) = (void *)GU(0x13f03e8);
    if (open_dir(&h, path, 3))
        return false;
    bool found = false;
    U before = length(path);
    for (;;) {
        int64_t num = 0;
        if (read_dir(&num, entries[depth], h, 4) || num <= 0 || num > 4)
            break;
        for (U j = 0; j < num && count < CAP && total_scanned < 20000; j++) {
            DirItem *it = &entries[depth][j];
            total_scanned++;
            it->name[769] = 0;
            path[before] = 0;
            if (it->kind || !it->name[0] || it->name[0] == '.')
                continue;
            if (!append(path, 360, it->name) || !append(path, 360, "/"))
                continue;
            if (equal(it->name, "nativeNX") && depth) {
                if (scan_outfit(path))
                    found = true;
            } else if (scan_folder(path, depth + 1))
                found = true;
        }
        if (total_scanned >= 20000 || count >= CAP)
            break;
    }
    path[before] = 0;
    close_dir(h);
    return found;
}
static void scan(void) {
    bind_files(false);
    init_text();
    char path[360] = ROOT;
    scan_folder(path, 0);
    index_files();
    // Serve the current catalog in memory through the native read-only
    // stream. No stale paths after reordering outfits, no writes to RomFS.
    static struct { U magic,count; char dirs[CAP][256]; } data;
    static Span paths;
    data.magic=0x314d5748;
    data.count=count;
    for (U i=1;i<=count;i++)cp(data.dirs[i-1],looks[i].dir,256);
    path_table.spans=&paths;
    append(path_table.file,sizeof(path_table.file),"app:/nativeNX/wardrobe/paths.bin");
    section(&path_table,0,(Byte*)&data,sizeof(data));
    LOG("catalog looks=%u files=%u bytes=%u", count, nfiles, cursor);
}
