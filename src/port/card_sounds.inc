    // Our own instruments, for the numbers that the game's songs ask for.
    case 0: { Wave w{}; for (int i = 0; i < 32; ++i) w[std::size_t(i)] = i < 16 ? 31 : 0; return w; }              // reed: a plain square
    case 5: { Wave w{}; for (int i = 0; i < 32; ++i) w[std::size_t(i)] = std::uint8_t(31 - i); return w; }         // strings: a falling saw
    case 6: case 25: return mix({9, 0, 2, 0, 1});       // soft square
    case 7: return mix({2, 9, 5, 3, 2, 2, 1, 1});       // an octave up, bright
    case 11: return mix({9, 1, 0, 1, 1, 1, 1, 1});      // round with a click
    case 12: return mix({9, 2, 0, 4, 0, 0, 0, 7});      // organ with a high stop
    case 15: return mix({8, 9, 0, 9, 4, 0, 4, 1});      // organ
    case 26: return mix({9, 8, 5, 3, 6, 1, 2, 3});      // brass
    case 37: return mix({5, 9, 5, 2, 3, 2, 2, 2});      // nasal, an octave up
    case 42: return mix({9, 2, 2, 1, 1, 1, 0, 1, 2, 1, 2, 2});   // buzzing bass
    case 44: return mix({4, 9, 1, 8, 4, 6, 2, 3});      // bells
