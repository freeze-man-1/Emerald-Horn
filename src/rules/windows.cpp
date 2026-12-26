#include "windows.hpp"
#include <vector>

namespace ed {
namespace {

using Row = std::vector<std::uint16_t>;

Row read_row(const TextScreen& screen, const Window& w, int row) {
    Row out;
    for (int i = 0; i < w.width; ++i) out.push_back(screen.place(w.left + i, w.top + row));
    return out;
}
void write_row(TextScreen& screen, const Window& w, int row, const Row& tiles) {
    for (int i = 0; i < w.width; ++i) screen.set_place(w.left + i, w.top + row, tiles[i]);
}

FramePart part_at(const FrameRow& row, int i, int width) { return i == 0 ? row.left : i == width - 1 ? row.right : row.middle; }

// A row that came from beside the frame, or goes there. Only the upper or the
// lower half of its text tiles is text, the rest shows the frame at the new place.
bool fit_to_frame(TextScreen& screen, TilePool& pool, const Frame& frame, Row& tiles, const FrameRow& parts, bool text_is_below, std::vector<int>& left_over) {
    const int width = int(tiles.size());
    for (int i = 0; i < width; ++i) {
        const auto part = part_at(parts, i, width); const int old = tiles[i] & 0xFFF;
        if (!pool.owns(old)) { tiles[i] = frame.part(part); continue; }
        auto tile = screen.tile(old); const auto piece = screen.tile(frame.pictures + int(part));
        const int text_dots = i == 0 ? 0x0F0F : i == width - 1 ? 0xF0F0 : 0xFFFF;
        for (int y = 0; y < 16; ++y) tile[y] = std::uint16_t(((y & 7) >= 4) == text_is_below ? (tile[y] & text_dots) | piece[y] : piece[y]);
        int fresh = pool.take();
        if (fresh) { left_over.push_back(old); screen.note_tile(fresh, old); } else fresh = old;      // no room for a copy: its own place will do, for nobody else shows it
        screen.set_tile(fresh, tile);
        tiles[i] = std::uint16_t(fresh | (tiles[i] & 0xF000));
    }
    return true;
}

} // namespace

void draw_frame_row(TextScreen& screen, const Window& w, const Frame& frame, int row, const FrameRow& parts) {
    for (int i = 0; i < w.width; ++i) screen.set_place(w.left + i, w.top + row, frame.part(part_at(parts, i, w.width)));
}

void draw_frame(TextScreen& screen, const Window& w, const Frame& frame) {
    draw_frame_row(screen, w, frame, 0, top_row);
    for (int row = 1; row < w.height - 1; ++row) draw_frame_row(screen, w, frame, row, inner_row);
    draw_frame_row(screen, w, frame, w.height - 1, bottom_row);
}

bool forget_row(const TextScreen& screen, TilePool& pool, const Window& w, int row) {
    const auto tiles = read_row(screen, w, row);
    for (auto tile = tiles.rbegin(); tile != tiles.rend(); ++tile) if (!pool.give_back(*tile & 0xFFF)) return false;
    return true;
}

bool forget_all(const TextScreen& screen, TilePool& pool, const Window& w) {
    for (int row = w.height - 1; row >= 0; --row) if (!forget_row(screen, pool, w, row)) return false;
    return true;
}

bool scroll_up(TextScreen& screen, TilePool& pool, const Window& w, const Frame& frame) {
    if (!forget_row(screen, pool, w, 0) || !forget_row(screen, pool, w, 1)) return false;
    std::vector<int> left_over;
    for (int row = 0; row + 2 < w.height; ++row) {
        auto tiles = read_row(screen, w, row + 2);
        if (row == 0) { if (!fit_to_frame(screen, pool, frame, tiles, top_row, true, left_over)) return false; }
        else if (row + 3 == w.height && !fit_to_frame(screen, pool, frame, tiles, inner_row, false, left_over)) return false;
        write_row(screen, w, row, tiles);
    }
    draw_frame_row(screen, w, frame, w.height - 2, inner_row); draw_frame_row(screen, w, frame, w.height - 1, bottom_row);
    for (const int tile : left_over) if (!pool.give_back(tile)) return false;
    return true;
}

bool scroll_down(TextScreen& screen, TilePool& pool, const Window& w, const Frame& frame) {
    if (!forget_row(screen, pool, w, w.height - 1) || !forget_row(screen, pool, w, w.height - 2)) return false;
    std::vector<int> left_over;
    for (int row = w.height - 1; row >= 2; --row) {
        auto tiles = read_row(screen, w, row - 2);
        if (row == 2) { if (!fit_to_frame(screen, pool, frame, tiles, inner_row, true, left_over)) return false; }
        else if (row + 1 == w.height && !fit_to_frame(screen, pool, frame, tiles, bottom_row, false, left_over)) return false;
        write_row(screen, w, row, tiles);
    }
    draw_frame_row(screen, w, frame, 0, top_row); draw_frame_row(screen, w, frame, 1, inner_row);
    for (const int tile : left_over) if (!pool.give_back(tile)) return false;
    return true;
}

void keep_background(const TextScreen& screen, PictureMemory& memory, const Window& w, int page) {
    int at = page << 8;
    for (int row = 0; row < w.height; ++row) for (const auto tile : read_row(screen, w, row)) memory.set_word(at++, tile);
}

void bring_back_background(TextScreen& screen, const PictureMemory& memory, const Window& w, int page) {
    int at = page << 8;
    for (int row = 0; row < w.height; ++row) {
        Row tiles; for (int i = 0; i < w.width; ++i) tiles.push_back(memory.word(at++));
        write_row(screen, w, row, tiles);
    }
}

} // namespace ed
