// Shared API 6 prefix, included for the live round and embedded preparation snapshot.
    unsigned count, tick, seed, held, pressed, released;
    float dt, time, aimX, aimY;
    uint32_t color[LC_PLAYERS], metal[2], logo;
    bool practice;
    LcPointer pointer;
    bool inputActive;
    int winner; // -1 running, -2 draw
    int rank, hero;
    unsigned badges;
    char event[56], sound[48];
    // A successful skin hit is delivered for one fixed tick.
    struct {
        bool hit;
        unsigned player;
        LcRegion region;
        LcVec at, from;
    } laser;
    LcHit hit;
    unsigned capabilities;
    bool firstPerson;
    bool fallRequested;
    LcAudioFrame audio; /* host snapshot, read only */
