#include <gtk/gtk.h>
#include <cairo.h>

#include "embedded_assets.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <ctime>
#include <map>
#include <random>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

// KindleChess: native GTK2 chess app for jailbroken Kindle devices.
// Features: legal chess, save/resume, human-vs-human, human-vs-local-UCI-engine.
// The UCI engine and the piece artwork can be compiled into this binary, so a
// single file is enough to run the game. An engine placed in bin/stockfish (or
// pointed at by KINDLECHESS_ENGINE) takes precedence over the built-in one.

// Stockfish refuses UCI_Elo values outside 1320..3190.
static const int kUciEloFloor = 1320;

// Default opponent strength. Stockfish cannot play below 1320 by UCI_Elo, so the
// default rating is served by Skill Level 0 plus a shortened search.
static const int kDefaultEngineElo = 1000;

// Coaching hints available per game.
static constexpr int kHintsPerGame = 7;

// ---------------------------------------------------------------------------
// Languages: 1 = Vietnamese (default), 0 = English. UI strings go through
// tr(); move notation, opening names and logs stay in English.
// ---------------------------------------------------------------------------

static int g_language = 1;

struct TrEntry {
    const char* en;
    const char* vi;
};

static const TrEntry kTranslations[] = {
    // Toolbar
    {"New", "Ván mới"},
    {"Undo", "Đi lại"},
    {"Resign", "Xin thua"},
    {"Settings", "Cài đặt"},
    {"Exit", "Thoát"},
    // Game status
    {"Nothing to undo.", "Không có nước để đi lại."},
    {"New game. White to move.", "Ván mới. Trắng đi trước."},
    {" to move.", " đi."},
    {"to move.", "đi"},
    {"CHECK!", "CHIẾU!"},
    {" is checkmated.", " bị chiếu hết (thua)."},
    {"Stalemate.", "Hết nước (hoà)."},
    {"White", "Trắng"},
    {"Black", "Đen"},
    {" wins by checkmate.", " thắng (chiếu hết)."},
    {"Draw by stalemate.", "Hoà do hết nước."},
    {"Draw by insufficient material.", "Hoà do không đủ lực lượng."},
    {"Draw by fifty-move rule.", "Hoà theo luật 50 nước."},
    {"Draw by threefold repetition.", "Hoà do lặp lại 3 lần."},
    {"White resigned. ", "Trắng xin thua. "},
    {"Black resigned. ", "Đen xin thua. "},
    {" wins.", " thắng."},
    {"Resumed saved game.", "Tiếp tục ván đã lưu."},
    {"Game Over", "Kết thúc"},
    // Toolbar / dialogs
    {"Start a new game?", "Bắt đầu ván mới?"},
    {"This will replace the current saved game.", "Ván đang chơi sẽ bị thay thế."},
    {"Cancel", "Huỷ"},
    {"Resign the game?", "Xin thua ván này?"},
    {" resigns and loses.", " xin thua và thua."},
    {"Promote to", "Thăng cấp"},
    {"Confirm move ", "Đi "},
    {"Confirm", "Đồng ý"},
    {"Review mode. ", "Xem lại ván. "},
    {" / ", " / "},
    {" plies", " nước"},
    {"Exit Review", "Tắt xem lại"},
    {"Prev", "Trước"},
    {"Next", "Sau"},
    {"Exit review mode before undo.", "Tắt xem lại trước khi đi lại."},
    {"Exit review mode before resigning.", "Tắt xem lại trước khi xin thua."},
    {"Exit review mode before requesting a hint.", "Tắt xem lại trước khi xin gợi ý."},
    {"Nothing to resign yet.", "Chưa đi nước nào."},
    // Settings
    {"Engine side and Elo are locked after the first move.", "Bên máy và Elo đã khoá sau nước đầu tiên."},
    {"Set engine side and Elo before making the first move.", "Chọn bên máy và Elo trước nước đầu tiên."},
    {"Engine: ", "Máy: "},
    {"Engine Locked: ", "Máy (khoá): "},
    {"Off", "Tắt"},
    {"On", "Bật"},
    {"Auto", "Tự động"},
    {"Easy", "Dễ"},
    {"Medium", "Trung bình"},
    {"Hard", "Khó"},
    // Evaluation wording (kid-friendly)
    {"Players", "Người chơi"},
    {"Player", "Người chơi"},
    {"Add", "Thêm"},
    {"Player name", "Tên người chơi"},
    {"Enter a name first.", "Nhập tên trước."},
    {"Name already exists.", "Tên đã tồn tại."},
    {"Player 1", "Người chơi 1"},
    {"History", "Lịch sử"},
    {"Training", "Luyện tập"},
    {"Exit Training", "Thoát luyện tập"},
    {"Level", "Cấp"},
    {"Level complete!", "Hoàn thành cấp!"},
    {"Not quite - try again.", "Chưa đúng - thử lại!"},
    {"Correct!", "Chính xác!"},
    {"Task", "Bài"},
    {"Loaded", "Đã nạp"},
    {"plies", "nước"},
    {"Could not load PGN.", "Không nạp được PGN."},
    {"Win", "Thắng"},
    {"Draw", "Hòa"},
    {"Loss", "Thua"},
    {"Level 1 - Mate in one", "Cấp 1 · Chiếu hết 1 nước"},
    {"Level 2 - Openings", "Cấp 2 · Khai cuộc"},
    {"Level 3 - Tactics", "Cấp 3 · Chiến thuật"},
    {"Level 4 - Middlegame", "Cấp 4 · Trung cuộc"},
    {"Level 5 - Endgame", "Cấp 5 · Tàn cuộc"},
    {"Level 6 - Gambits", "Cấp 6 · Gambit"},
    {"Level 7 - Advantage", "Cấp 7 · Chiếm lợi thế"},
    {"Step", "Bước"},
    {"Lesson complete!", "Hoàn thành bài!"},
    {"Try again", "Thử lại"},
    {"Next lesson", "Bài mới"},
    {"Lesson", "Bài"},
    {"lessons", "bài"},
    {"done", "(xong)"},
    {"No saved games yet.", "Chưa có ván nào được lưu."},
    {"Move the knight to f3", "Đưa Mã tới ô f3"},
    {"Push the e-pawn two squares forward", "Đẩy tốt e đi 2 ô (tới e4)"},
    {"Move the rook to a5", "Đưa Xe tới ô a5"},
    {"Move the bishop to h6", "Đưa Tượng tới ô h6"},
    {"Move the queen to b5", "Đưa Hậu tới ô b5"},
    {"Move the king to d2", "Đưa Vua tới ô d2"},
    {"Move the other knight to c3", "Đưa Mã kia tới ô c3"},
    {"Move the rook to a8", "Đưa Xe tới ô a8"},
    {"Capture the black pawn on d5", "Ăn tốt Đen ở ô d5"},
    {"Capture the pawn on d4 with the knight", "Dùng Mã ăn tốt ở ô d4"},
    {"Capture the black queen", "Ăn Hậu Đen"},
    {"Capture with the e-pawn", "Dùng tốt e ăn quân ở d4"},
    {"Capture the pawn with the bishop", "Dùng Tượng ăn tốt ở ô d5"},
    {"Capture the pawn with the king", "Dùng Vua ăn tốt ở ô d4"},
    {"Checkmate in one move (back rank)", "Chiếu hết 1 nước (hàng sau)"},
    {"Checkmate in one move (two rooks)", "Chiếu hết 1 nước (2 xe)"},
    {"Smothered mate - one knight move", "Chiếu hết bí 1 nước (Mã)"},
    {"Checkmate in one move with the queen", "Chiếu hết 1 nước bằng Hậu"},
    {"Back-rank mate with the queen", "Chiếu hết hàng sau bằng Hậu"},
    {"Move the knight to e5", "Đưa Mã tới ô e5"},
    {"Move the rook to h4", "Đưa Xe tới ô h4"},
    {"Move the bishop to g6", "Đưa Tượng tới ô g6"},
    {"Move the queen to a8", "Đưa Hậu tới ô a8"},
    {"Move the king to g2", "Đưa Vua tới ô g2"},
    {"Push the d-pawn two squares forward", "Đẩy tốt d đi 2 ô (tới d5)"},
    {"Capture the pawn on e6 with the knight", "Dùng Mã ăn tốt ở ô e6"},
    {"Capture the bishop with the rook", "Dùng Xe ăn Tượng ở ô e4"},
    {"Capture the knight with the queen", "Dùng Hậu ăn Mã ở ô c3"},
    {"Capture the pawn with the bishop", "Dùng Tượng ăn tốt ở ô e4"},
    {"Capture with the a-pawn", "Dùng tốt a ăn quân ở ô b5"},
    {"Capture the pawn with the king", "Dùng Vua ăn tốt ở ô e4"},
    {"Mate in one - queen to the back rank", "Chiếu hết 1 nước - Hậu xuống hàng sau"},
    {"Promote the pawn with checkmate", "Thăng tốt và chiếu hết"},
    {"Checkmate!", "Chiếu hết!"},
    {"is about to checkmate.", "chiếu hết sau"},
    {"moves", "nước"},
    {"Hint limit reached (7 per game).", "Đã dùng hết 7 gợi ý của ván."},
    {"left", "còn"},
    {"About equal", "Ngang nhau"},
    {"White is slightly stronger.", "Trắng hơn một chút"},
    {"Black is slightly stronger.", "Đen hơn một chút"},
    {"White is stronger.", "Trắng mạnh hơn"},
    {"Black is stronger.", "Đen mạnh hơn"},
    {"White is much stronger.", "Trắng mạnh hơn nhiều"},
    {"Black is much stronger.", "Đen mạnh hơn nhiều"},
    {"White is winning.", "Trắng thắng chắc"},
    {"Black is winning.", "Đen thắng chắc"},
    {"White is winning easily.", "Trắng thắng gần như chắc"},
    {"Black is winning easily.", "Đen thắng gần như chắc"},
    {"Hint", "Gợi ý"},
    {"Restart Engine", "Nạp lại máy"},
    {"Confirm Moves: ", "Xác nhận nước: "},
    {"Save / Load", "Lưu / Mở"},
    {"Review Game", "Xem lại ván"},
    {"Coordinates: ", "Tọa độ: "},
    {"Move List: ", "Nước đi: "},
    {"Pieces: ", "Quân: "},
    {"Flip: ", "Xoay bàn: "},
    {"Language", "Ngôn ngữ"},
    {"Reset Score", "Xoá tỉ số"},
    {"Score reset.", "Đã xoá tỉ số."},
    {"Font -", "Chữ -"},
    {"Font +", "Chữ +"},
    {"Close Settings", "Đóng"},
    {"Save / Load Games", "Lưu / Mở ván"},
    {"Five local save slots. Loading replaces the current board.", "5 ô lưu. Mở ván sẽ thay ván hiện tại."},
    {"Save ", "Lưu "},
    {"Load ", "Mở "},
    {"Del ", "Xoá "},
    {"Back", "Quay lại"},
    // Status messages
    {"Score: ", "Tỉ số: "},
    {"Move ", "Nước "},
    {"Engine thinking at Elo ", "Máy đang nghĩ (Elo "},
    {"...", "..."},
    {"Blunder mode.", "Máy nhường nước."},
    {"Stockfish calculating hint...", "Đang tính gợi ý..."},
    {"Hint: ", "Gợi ý: "},
    {"No hint available.", "Không có gợi ý."},
    {"No legal moves available.", "Không có nước hợp lệ."},
    {"Illegal move.", "Nước không hợp lệ."},
    {"Engine produced no move.", "Máy không trả nước."},
    {"Engine sent illegal move: ", "Máy trả nước sai: "},
    {"Engine restarted.", "Đã nạp lại máy."},
    {"Could not export PGN.", "Không xuất được PGN."},
    {"PGN saved to ", "Đã lưu PGN: "},
    {"Saved to slot ", "Đã lưu ô "},
    {"Loaded slot ", "Đã mở ô "},
    {"Deleted slot ", "Đã xoá ô "},
    {"Slot ", "Ô "},
    {"Empty", "Trống"},
    {"Invalid", "Lỗi"},
    {" ply, ", " nước, "},
    {" to move", " đến lượt"},
    {" finished", " đã kết thúc"},
    {" is empty or invalid.", " trống hoặc lỗi."},
    {"Piece set: ", "Bộ quân: "},
    {"Board flip: ", "Xoay bàn: "},
    {"Save file had an invalid move. Started a new game.", "File lưu có nước sai. Bắt đầu ván mới."},
};

static std::string tr(const char* en) {
    if (g_language == 0) return en;
    for (const auto& t : kTranslations)
        if (std::strcmp(t.en, en) == 0) return t.vi;
    return en;
}

// Wrapped variants so call sites can tr() whole prefixes.
static std::string tr(const std::string& en) {
    if (g_language == 0) return en;
    for (const auto& t : kTranslations)
        if (en == t.en) return t.vi;
    return en;
}

static std::string languageLabel() {
    return g_language == 1 ? "Tiếng Việt" : "English";
}

static std::string trSide(bool white) {
    return tr(white ? "White" : "Black");
}

static bool in_bounds(int r, int f) { return r >= 0 && r < 8 && f >= 0 && f < 8; }
static int sq(int r, int f) { return r * 8 + f; }
static int row_of(int s) { return s / 8; }
static int file_of(int s) { return s % 8; }
static bool is_white_piece(char p) { return p >= 'A' && p <= 'Z'; }
static char piece_type(char p) { return (char)std::tolower((unsigned char)p); }
static std::string square_name(int s) {
    std::string out;
    out.push_back((char)('a' + file_of(s)));
    out.push_back((char)('8' - row_of(s)));
    return out;
}
static int parse_square(const std::string& s) {
    if (s.size() < 2) return -1;
    int f = s[0] - 'a';
    int r = '8' - s[1];
    if (!in_bounds(r, f)) return -1;
    return sq(r, f);
}
// Directory of the running binary. argv[0] is used first because /proc/self/exe
// points at the dynamic loader when the game is started through it.
static std::string executable_dir(const char* argv0) {
    std::string path;
    if (argv0 && strchr(argv0, '/')) path = argv0;
    if (path.empty()) {
        char buf[4096];
        ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n <= 0) return "";
        buf[n] = '\0';
        path = buf;
    }
    size_t pos = path.rfind('/');
    if (pos == std::string::npos) return "";
    std::string dir = path.substr(0, pos);
    if (dir.empty()) return "/";
    if (dir[0] != '/') {
        char cwd[4096];
        if (!getcwd(cwd, sizeof(cwd))) return "";
        dir = std::string(cwd) + "/" + dir;
    }
    return dir;
}

static std::string g_executable_dir;

static std::string home_dir();

// ---------------------------------------------------------------------------
// Player profiles: every player keeps their own settings, save, slots and
// game archive under profiles/<name>/. "player1" is the default profile and
// keeps using the legacy home/data location, so existing installs migrate
// without moving any files.
// ---------------------------------------------------------------------------

static std::string g_profile = "player1";

struct RectButton;
static bool pointInButton(const RectButton& b, int x, int y);

static std::string profiles_dir() { return home_dir() + "/profiles"; }

static std::string global_config_path() { return home_dir() + "/data/config.txt"; }

static std::string lastProfile = "player1";

static std::string sanitizeProfileName(const std::string& raw) {
    std::string out;
    bool lastSpace = true;
    for (char c : raw) {
        if (std::isalnum((unsigned char)c) || c == '_' || c == '-') {
            out += (char)c;
            lastSpace = false;
        } else if ((c == ' ' || c == '.') && !lastSpace && !out.empty()) {
            out += ' ';
            lastSpace = true;
        }
        if (out.size() >= 16) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

static std::string profileDisplayName(const std::string& name) {
    return name == "player1" ? tr("Player 1") : name;
}

// All per-player storage lives under the active profile's data directory.
// mkdir that creates missing parent directories too.
static void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur += path[i];
        if (path[i] == '/' && i > 0) {
            mkdir(cur.c_str(), 0755);
        }
    }
    if (!path.empty()) mkdir(path.c_str(), 0755);
}

static std::string data_root() {
    if (g_profile.empty() || g_profile == "player1") return home_dir() + "/data";  // legacy default profile
    return profiles_dir() + "/" + g_profile + "/data";
}

static void loadGlobalConfig() {
    std::ifstream f(global_config_path().c_str());
    if (!f) { lastProfile = "player1"; return; }
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("last_profile=", 0) == 0) lastProfile = sanitizeProfileName(line.substr(13));
    }
    if (lastProfile.empty()) lastProfile = "player1";
}

static void saveGlobalConfig() {
    mkdirs(home_dir() + "/data");
    std::ofstream f(global_config_path().c_str());
    if (!f) return;
    f << "last_profile=" << g_profile << "\n";
}

// Known profiles: the built-in default first, then the created ones.
static std::vector<std::string> loadProfileList() {
    std::vector<std::string> out{"player1"};
    DIR* d = opendir(profiles_dir().c_str());
    if (d) {
        struct dirent* ent;
        while ((ent = readdir(d)) != nullptr) {
            std::string name = ent->d_name;
            if (name == "." || name == ".." || name == "player1") continue;
            std::string full = profiles_dir() + "/" + name;
            struct stat st{};
            if (stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) out.push_back(name);
        }
        closedir(d);
    }
    std::sort(out.begin() + 1, out.end());
    return out;
}

static bool createProfile(const std::string& name) {
    std::string clean = sanitizeProfileName(name);
    if (clean.empty()) return false;
    auto list = loadProfileList();
    for (const auto& existing : list) {
        std::string a = existing, b = clean;
        std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c){ return (char)std::tolower(c); });
        std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c){ return (char)std::tolower(c); });
        if (a == b) return false;  // already exists
    }
    mkdirs(profiles_dir());
    mkdirs(profiles_dir() + "/" + clean + "/data/slots");
    mkdirs(profiles_dir() + "/" + clean + "/data/games");
    return true;
}

static bool dir_is_writable(const std::string& dir) {
    return access(dir.c_str(), W_OK) == 0;
}

// mkdir that creates missing parent directories too.
static std::string home_dir() {
    const char* h = std::getenv("KINDLECHESS_HOME");
    if (h && *h) {
        mkdirs(h);
        return h;
    }
    static std::string cached;
    if (!cached.empty()) return cached;
    // Single binary mode: keep saves, settings and artwork next to the
    // executable instead of a fixed install location. "kindlechess.sdr"
    // follows the Kindle sidecar directory convention; the data folder is
    // migrated transparently from the older "kindlechess-data" name.
    std::string exe = g_executable_dir;
    // When launched through the dynamic loader (/lib/ld-linux-armhf.so.3 ...)
    // /proc/self/exe points at the loader, not at the game — ignore it.
    if (!exe.empty() && exe.rfind("/lib", 0) == 0) exe.clear();
    if (!exe.empty()) {
        std::string candidate = exe + "/kindlechess.sdr";
        std::string legacy = exe + "/kindlechess-data";
        struct stat lst{}, nst{};
        if (stat(legacy.c_str(), &lst) == 0 && S_ISDIR(lst.st_mode) &&
            stat(candidate.c_str(), &nst) != 0) {
            rename(legacy.c_str(), candidate.c_str());
        }
        mkdir(candidate.c_str(), 0755);
        if (dir_is_writable(candidate)) {
            cached = candidate;
            return cached;
        }
    }
    // Standard Documents location for the single-file install.
    cached = "/mnt/us/Documents/kindlechess.sdr";
    mkdir(cached.c_str(), 0755);
    if (dir_is_writable(cached)) return cached;
    cached = "/mnt/us/extensions/kindlechess";
    if (dir_is_writable(cached)) return cached;
    cached = "/tmp/kindlechess.sdr";
    mkdir(cached.c_str(), 0755);
    return cached;
}
static std::string save_path() { return data_root() + "/save.txt"; }
static std::string settings_path() { return data_root() + "/settings.txt"; }
static std::string engine_log_path() { return home_dir() + "/data/engine.log"; }
static std::string games_dir() { return data_root() + "/games"; }
static std::string slots_dir() { return data_root() + "/slots"; }
static std::string slot_path(int n) { return slots_dir() + "/slot" + std::to_string(n) + ".txt"; }
static std::string pieces_custom_dir() { return home_dir() + "/pieces/custom"; }
static std::string pieces_default_dir() { return home_dir() + "/pieces/default"; }


static void append_engine_log(const std::string& msg) {
    static bool dirEnsured = false;
    if (!dirEnsured) {
        mkdir((home_dir() + "/data").c_str(), 0755);
        dirEnsured = true;
    }
    std::ofstream f(engine_log_path().c_str(), std::ios::app);
    if (!f) return;
    struct timeval tv{};
    gettimeofday(&tv, nullptr);
    f << "[" << tv.tv_sec << "." << tv.tv_usec << "] " << msg << "\n";
}

struct Move {
    int from = -1;
    int to = -1;
    char promotion = 0;      // lowercase q/r/b/n, 0 otherwise
    bool en_passant = false;
    bool castle = false;
};

struct Position {
    std::array<char, 64> b{};
    bool white_to_move = true;
    bool castle_wk = true, castle_wq = true, castle_bk = true, castle_bq = true;
    int ep_square = -1;
    int halfmove_clock = 0;
    int fullmove_number = 1;
    std::vector<std::string> uci_moves;
};

class ChessGame {
public:
    ChessGame() { reset(); }

    // Set once the finished game has been counted in the win/loss record.
    bool scored = false;
    // Hints used in the current game (persisted through the save file).
    int hintsUsed = 0;

    void reset() {
        pos = Position();
        const char* start = "rnbqkbnrpppppppp................................PPPPPPPPRNBQKBNR";
        for (int i = 0; i < 64; ++i) pos.b[i] = start[i];
        history.clear();
        scored = false;
        hintsUsed = 0;
        invalidateDerived();
        message = tr("New game. White to move.");
    }

    const Position& state() const { return pos; }
    const std::string& status() const { return message; }
    const std::vector<std::string>& uciMoves() const { return pos.uci_moves; }
    bool whiteToMove() const { return pos.white_to_move; }
    char pieceAt(int s) const { return pos.b[s]; }

    // Square of the side-to-move king while in check, -1 otherwise.
    int checkSquare() const {
        int k = kingSquare(pos.white_to_move);
        if (k >= 0 && isSquareAttacked(k, !pos.white_to_move)) return k;
        return -1;
    }

    // Rebuilds the status line after the language setting became known (the
    // ChessGame constructor runs before settings are loaded). A generic
    // "to move" status may be replaced by the resume notice, but important
    // states (check, mate, stalemate...) always win.
    void retranslateStatus(bool resumed) {
        updateStatus();
        std::string generic = trSide(pos.white_to_move) + " " + tr("to move.");
        if (resumed && message == generic && !pos.uci_moves.empty())
            message = tr("Resumed saved game.");
    }

    std::string fen() const {
        std::ostringstream os;
        for (int r = 0; r < 8; ++r) {
            int empty = 0;
            for (int f = 0; f < 8; ++f) {
                char p = pos.b[sq(r, f)];
                if (p == '.') empty++;
                else {
                    if (empty) { os << empty; empty = 0; }
                    os << p;
                }
            }
            if (empty) os << empty;
            if (r != 7) os << '/';
        }
        os << (pos.white_to_move ? " w " : " b ");
        std::string c;
        if (pos.castle_wk) c += 'K';
        if (pos.castle_wq) c += 'Q';
        if (pos.castle_bk) c += 'k';
        if (pos.castle_bq) c += 'q';
        os << (c.empty() ? "-" : c) << ' ';
        os << (pos.ep_square >= 0 ? square_name(pos.ep_square) : "-");
        os << ' ' << pos.halfmove_clock << ' ' << pos.fullmove_number;
        return os.str();
    }

    std::vector<Move> legalMoves() const {
        std::vector<Move> pseudos;
        generatePseudo(pseudos);
        std::vector<Move> legal;
        legal.reserve(pseudos.size());
        bool movingWhite = pos.white_to_move;
        for (const Move& m : pseudos) {
            ChessGame copy = *this;
            copy.applyNoHistory(m);
            int k = copy.kingSquare(movingWhite);
            if (k >= 0 && !copy.isSquareAttacked(k, !movingWhite)) legal.push_back(m);
        }
        return legal;
    }

    std::vector<Move> legalMovesFrom(int from) const {
        std::vector<Move> out;
        for (const auto& m : legalMoves()) if (m.from == from) out.push_back(m);
        return out;
    }

    bool needsPromotionChoice(int from, int to) const {
        for (const auto& m : legalMoves()) {
            if (m.from == from && m.to == to && m.promotion) return true;
        }
        return false;
    }

    bool makeMove(int from, int to, char promotion = 0) {
        promotion = (char)std::tolower((unsigned char)promotion);
        auto moves = legalMoves();
        for (const auto& m : moves) {
            if (m.from != from || m.to != to) continue;
            if (m.promotion) {
                char want = promotion ? promotion : 'q';
                if (m.promotion != want) continue;
            }
            history.push_back(pos);
            std::string uci = square_name(m.from) + square_name(m.to);
            if (m.promotion) uci.push_back(m.promotion);
            applyNoHistory(m);
            pos.uci_moves.push_back(uci);
            invalidateDerived();
            updateStatus();
            return true;
        }
        message = tr("Illegal move.");
        return false;
    }

    bool makeUciMove(const std::string& uci) {
        if (uci.size() < 4) return false;
        int from = parse_square(uci.substr(0, 2));
        int to = parse_square(uci.substr(2, 2));
        char promo = uci.size() >= 5 ? uci[4] : 0;
        return makeMove(from, to, promo);
    }

    bool undo() {
        if (history.empty()) {
            message = tr("Nothing to undo.");
            return false;
        }
        pos = history.back();
        history.pop_back();
        invalidateDerived();
        updateStatus();
        return true;
    }

    void save() const {
        std::string dir = home_dir() + "/data";
        mkdir(dir.c_str(), 0755);
        saveTo(save_path());
    }

    void saveTo(const std::string& path) const {
        std::ofstream f(path.c_str());
        if (!f) return;
        f << "KINDLECHESS 1\n";
        f << "moves=";
        for (size_t i = 0; i < pos.uci_moves.size(); ++i) {
            if (i) f << ' ';
            f << pos.uci_moves[i];
        }
        f << "\n";
        // App-level marker: the finished game has already been counted in the
        // win/loss record, so reloading it does not count it again.
        if (scored) f << "scored=1\n";
        if (hintsUsed > 0) f << "hints=" << hintsUsed << "\n";
    }

    bool load() { return loadFrom(save_path()); }

    bool loadFrom(const std::string& path) {
        std::ifstream f(path.c_str());
        if (!f) return false;
        std::string line, movesLine;
        bool fileScored = false;
        int fileHints = 0;
        std::getline(f, line);
        while (std::getline(f, line)) {
            if (line.rfind("moves=", 0) == 0) movesLine = line.substr(6);
            else if (line.rfind("scored=1", 0) == 0) fileScored = true;
            else if (line.rfind("hints=", 0) == 0) fileHints = clampIntLocal(std::atoi(line.c_str() + 6), 0, kHintsPerGame);
        }
        reset();
        // reset() clears the per-game flags, so re-apply the file values here.
        scored = fileScored;
        hintsUsed = fileHints;
        std::istringstream ss(movesLine);
        std::string mv;
        bool any = false;
        while (ss >> mv) {
            if (!makeUciMove(mv)) {
                message = tr("Save file had an invalid move. Started a new game.");
                reset();
                return false;
            }
            any = true;
        }
        history.clear();
        if (any) message = tr("Resumed saved game.");
        return any;
    }

    // Derived views of the move list are expensive to rebuild (each replays
    // the whole game), and the board redraws on every tap — so they are
    // cached and invalidated only when the move list actually changes.
    Position positionAfterPly(int ply) const {
        int n = clampIntLocal(ply, 0, (int)pos.uci_moves.size());
        if (posCacheDirty || posCachePly != n) {
            ChessGame tmp;
            tmp.reset();
            for (int i = 0; i < n; ++i) tmp.makeUciMove(pos.uci_moves[i]);
            posCache = tmp.pos;
            posCachePly = n;
            posCacheDirty = false;
        }
        return posCache;
    }

    std::string sanForUci(const std::string& uci) const {
        if (uci.size() < 4) return uci;
        int from = parse_square(uci.substr(0, 2));
        int to = parse_square(uci.substr(2, 2));
        char promo = uci.size() >= 5 ? (char)std::tolower((unsigned char)uci[4]) : 0;
        for (const auto& m : legalMoves()) {
            if (m.from != from || m.to != to) continue;
            if (m.promotion && promo && m.promotion != promo) continue;
            if (m.promotion && !promo) continue;
            return sanForMove(m);
        }
        return uci;
    }

    std::vector<std::string> sanMoveList() const {
        if (!sanCacheDirty) return sanCache;
        std::vector<std::string> out;
        ChessGame tmp;
        tmp.reset();
        for (const auto& u : pos.uci_moves) {
            out.push_back(tmp.sanForUci(u));
            tmp.makeUciMove(u);
        }
        sanCache = out;
        sanCacheDirty = false;
        return out;
    }

    std::pair<std::vector<char>, std::vector<char>> capturedPieces() const {
        if (!capsCacheDirty) return capsCache;
        std::vector<char> byWhite, byBlack;
        ChessGame tmp;
        tmp.reset();
        for (const auto& u : pos.uci_moves) {
            if (u.size() < 4) break;
            int from = parse_square(u.substr(0,2));
            int to = parse_square(u.substr(2,2));
            char promo = u.size() >= 5 ? (char)std::tolower((unsigned char)u[4]) : 0;
            bool found = false;
            for (const auto& m : tmp.legalMoves()) {
                if (m.from != from || m.to != to) continue;
                if (m.promotion && promo && m.promotion != promo) continue;
                if (m.promotion && !promo) continue;
                char moving = tmp.pos.b[m.from];
                char captured = tmp.capturedPieceForMove(m);
                if (captured != '.') {
                    if (is_white_piece(moving)) byWhite.push_back(captured);
                    else byBlack.push_back(captured);
                }
                tmp.applyNoHistory(m);
                tmp.pos.uci_moves.push_back(u);
                found = true;
                break;
            }
            if (!found) break;
        }
        sortCaptured(byWhite);
        sortCaptured(byBlack);
        capsCache = {byWhite, byBlack};
        capsCacheDirty = false;
        return capsCache;
    }

    bool isInsufficientMaterial() const {
        std::vector<std::pair<char,int>> pieces;
        for (int i = 0; i < 64; ++i) {
            char p = pos.b[i];
            if (p == '.' || piece_type(p) == 'k') continue;
            pieces.push_back({p, i});
        }
        if (pieces.empty()) return true;
        if (pieces.size() == 1) {
            char t = piece_type(pieces[0].first);
            return t == 'b' || t == 'n';
        }
        bool allBishops = true;
        int color = -1;
        for (auto& pi : pieces) {
            if (piece_type(pi.first) != 'b') { allBishops = false; break; }
            int c = (row_of(pi.second) + file_of(pi.second)) & 1;
            if (color < 0) color = c;
            else if (c != color) allBishops = false;
        }
        return allBishops;
    }

    bool isFiftyMoveDraw() const { return pos.halfmove_clock >= 100; }

    bool isThreefoldRepetition() const {
        std::map<std::string, int> seen;
        ChessGame tmp;
        tmp.reset();
        seen[tmp.positionKey(tmp.pos)]++;
        for (const auto& u : pos.uci_moves) {
            if (!tmp.makeUciMove(u)) break;
            seen[tmp.positionKey(tmp.pos)]++;
            if (seen[tmp.positionKey(tmp.pos)] >= 3) return true;
        }
        return false;
    }

    bool isCheckmate() const {
        auto moves = legalMoves();
        if (!moves.empty()) return false;
        int k = kingSquare(pos.white_to_move);
        return k >= 0 && isSquareAttacked(k, !pos.white_to_move);
    }

    bool isStalemate() const {
        auto moves = legalMoves();
        if (!moves.empty()) return false;
        int k = kingSquare(pos.white_to_move);
        return k >= 0 && !isSquareAttacked(k, !pos.white_to_move);
    }

    std::string gameOverMessage() const {
        if (isCheckmate()) return trSide(!pos.white_to_move) + tr(" wins by checkmate.");
        if (isStalemate()) return tr("Draw by stalemate.");
        if (isInsufficientMaterial()) return tr("Draw by insufficient material.");
        if (isFiftyMoveDraw()) return tr("Draw by fifty-move rule.");
        if (isThreefoldRepetition()) return tr("Draw by threefold repetition.");
        return "";
    }

    std::string resultString() const {
        if (isCheckmate()) return pos.white_to_move ? "0-1" : "1-0";
        if (isStalemate() || isInsufficientMaterial() || isFiftyMoveDraw() || isThreefoldRepetition()) return "1/2-1/2";
        return "*";
    }

private:
    Position pos;
    std::vector<Position> history;
    std::string message;

    // Caches for the expensive derived views (whole-game replays). All of
    // them depend only on the move list, so one dirty flag set covers each;
    // the flag is bumped from the mutating entry points.
    mutable std::vector<std::string> sanCache;
    mutable std::pair<std::vector<char>, std::vector<char>> capsCache;
    mutable Position posCache;
    mutable int posCachePly = -1;
    mutable bool sanCacheDirty = true;
    mutable bool capsCacheDirty = true;
    mutable bool posCacheDirty = true;

    void invalidateDerived() const {
        sanCacheDirty = true;
        capsCacheDirty = true;
        posCacheDirty = true;
    }

    static int clampIntLocal(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

    static int pieceSortValue(char p) {
        switch (piece_type(p)) {
            case 'q': return 0;
            case 'r': return 1;
            case 'b': return 2;
            case 'n': return 3;
            case 'p': return 4;
        }
        return 5;
    }

    static void sortCaptured(std::vector<char>& v) {
        std::sort(v.begin(), v.end(), [](char a, char b) {
            int va = pieceSortValue(a), vb = pieceSortValue(b);
            if (va != vb) return va < vb;
            return a < b;
        });
    }

    char capturedPieceForMove(const Move& m) const {
        char moving = pos.b[m.from];
        if (m.en_passant) {
            int cap = is_white_piece(moving) ? m.to + 8 : m.to - 8;
            if (cap >= 0 && cap < 64) return pos.b[cap];
            return '.';
        }
        return pos.b[m.to];
    }

    std::string positionKey(const Position& p) const {
        std::string k;
        k.reserve(90);
        for (char c : p.b) k.push_back(c);
        k.push_back(p.white_to_move ? 'w' : 'b');
        k.push_back(p.castle_wk ? 'K' : '-');
        k.push_back(p.castle_wq ? 'Q' : '-');
        k.push_back(p.castle_bk ? 'k' : '-');
        k.push_back(p.castle_bq ? 'q' : '-');
        if (p.ep_square >= 0) k += square_name(p.ep_square);
        else k += "--";
        return k;
    }

public:
    void clearHistory() { history.clear(); }

    std::string sanForMove(const Move& m) const {
        char moving = pos.b[m.from];
        bool white = is_white_piece(moving);
        char t = piece_type(moving);
        if (t == 'k' && m.castle) return m.to > m.from ? "O-O" : "O-O-O";

        bool capture = capturedPieceForMove(m) != '.';
        std::string san;
        if (t != 'p') {
            char letter = ' ';
            if (t == 'n') letter = 'N';
            else if (t == 'b') letter = 'B';
            else if (t == 'r') letter = 'R';
            else if (t == 'q') letter = 'Q';
            else if (t == 'k') letter = 'K';
            san.push_back(letter);

            bool sameFile = false, sameRank = false, needDisambig = false;
            for (const auto& other : legalMoves()) {
                if (other.from == m.from || other.to != m.to) continue;
                char op = pos.b[other.from];
                if (op == '.' || is_white_piece(op) != white || piece_type(op) != t) continue;
                needDisambig = true;
                if (file_of(other.from) == file_of(m.from)) sameFile = true;
                if (row_of(other.from) == row_of(m.from)) sameRank = true;
            }
            if (needDisambig) {
                if (!sameFile) san.push_back((char)('a' + file_of(m.from)));
                else if (!sameRank) san.push_back((char)('8' - row_of(m.from)));
                else {
                    san.push_back((char)('a' + file_of(m.from)));
                    san.push_back((char)('8' - row_of(m.from)));
                }
            }
        } else if (capture) {
            san.push_back((char)('a' + file_of(m.from)));
        }

        if (capture) san.push_back('x');
        san += square_name(m.to);
        if (m.promotion) {
            san += '=';
            san.push_back((char)std::toupper((unsigned char)m.promotion));
        }

        ChessGame after = *this;
        after.applyNoHistory(m);
        int k = after.kingSquare(after.pos.white_to_move);
        bool inCheck = k >= 0 && after.isSquareAttacked(k, !after.pos.white_to_move);
        if (inCheck) san += after.legalMoves().empty() ? "#" : "+";
        return san;
    }


    bool enemyAt(int s, bool white) const {
        char p = pos.b[s];
        if (p == '.') return false;
        return is_white_piece(p) != white;
    }

    int kingSquare(bool white) const {
        char k = white ? 'K' : 'k';
        for (int i = 0; i < 64; ++i) if (pos.b[i] == k) return i;
        return -1;
    }

    bool isSquareAttacked(int target, bool byWhite) const {
        int r = row_of(target), f = file_of(target);

        // Pawns attacking target.
        if (byWhite) {
            int pr = r + 1;
            if (pr < 8) {
                if (f > 0 && pos.b[sq(pr, f - 1)] == 'P') return true;
                if (f < 7 && pos.b[sq(pr, f + 1)] == 'P') return true;
            }
        } else {
            int pr = r - 1;
            if (pr >= 0) {
                if (f > 0 && pos.b[sq(pr, f - 1)] == 'p') return true;
                if (f < 7 && pos.b[sq(pr, f + 1)] == 'p') return true;
            }
        }

        static const int knight[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
        for (auto& d : knight) {
            int rr = r + d[0], ff = f + d[1];
            if (!in_bounds(rr, ff)) continue;
            char p = pos.b[sq(rr, ff)];
            if (p == (byWhite ? 'N' : 'n')) return true;
        }

        static const int king[8][2] = {{-1,-1},{-1,0},{-1,1},{0,-1},{0,1},{1,-1},{1,0},{1,1}};
        for (auto& d : king) {
            int rr = r + d[0], ff = f + d[1];
            if (!in_bounds(rr, ff)) continue;
            char p = pos.b[sq(rr, ff)];
            if (p == (byWhite ? 'K' : 'k')) return true;
        }

        static const int bishop[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
        for (auto& d : bishop) {
            int rr = r + d[0], ff = f + d[1];
            while (in_bounds(rr, ff)) {
                char p = pos.b[sq(rr, ff)];
                if (p != '.') {
                    if (is_white_piece(p) == byWhite && (piece_type(p) == 'b' || piece_type(p) == 'q')) return true;
                    break;
                }
                rr += d[0]; ff += d[1];
            }
        }

        static const int rook[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
        for (auto& d : rook) {
            int rr = r + d[0], ff = f + d[1];
            while (in_bounds(rr, ff)) {
                char p = pos.b[sq(rr, ff)];
                if (p != '.') {
                    if (is_white_piece(p) == byWhite && (piece_type(p) == 'r' || piece_type(p) == 'q')) return true;
                    break;
                }
                rr += d[0]; ff += d[1];
            }
        }
        return false;
    }

    void addMove(std::vector<Move>& out, int from, int to, char promo = 0, bool ep = false, bool castle = false) const {
        Move m; m.from = from; m.to = to; m.promotion = promo; m.en_passant = ep; m.castle = castle;
        out.push_back(m);
    }

    void addSlide(std::vector<Move>& out, int from, const int dirs[][2], int n, bool white) const {
        int r = row_of(from), f = file_of(from);
        for (int i = 0; i < n; ++i) {
            int rr = r + dirs[i][0], ff = f + dirs[i][1];
            while (in_bounds(rr, ff)) {
                int to = sq(rr, ff);
                char p = pos.b[to];
                if (p == '.') addMove(out, from, to);
                else {
                    if (is_white_piece(p) != white) addMove(out, from, to);
                    break;
                }
                rr += dirs[i][0]; ff += dirs[i][1];
            }
        }
    }

    void generatePseudo(std::vector<Move>& out) const {
        bool white = pos.white_to_move;
        for (int from = 0; from < 64; ++from) {
            char p = pos.b[from];
            if (p == '.' || is_white_piece(p) != white) continue;
            int r = row_of(from), f = file_of(from);
            char t = piece_type(p);
            if (t == 'p') {
                int dir = white ? -1 : 1;
                int startRow = white ? 6 : 1;
                int promRow = white ? 0 : 7;
                int oneR = r + dir;
                if (in_bounds(oneR, f) && pos.b[sq(oneR, f)] == '.') {
                    int to = sq(oneR, f);
                    if (oneR == promRow) {
                        addMove(out, from, to, 'q'); addMove(out, from, to, 'r');
                        addMove(out, from, to, 'b'); addMove(out, from, to, 'n');
                    } else {
                        addMove(out, from, to);
                        int twoR = r + 2 * dir;
                        if (r == startRow && in_bounds(twoR, f) && pos.b[sq(twoR, f)] == '.') addMove(out, from, sq(twoR, f));
                    }
                }
                for (int df : {-1, 1}) {
                    int cr = r + dir, cf = f + df;
                    if (!in_bounds(cr, cf)) continue;
                    int to = sq(cr, cf);
                    if (enemyAt(to, white) || to == pos.ep_square) {
                        bool ep = (to == pos.ep_square && pos.b[to] == '.');
                        if (cr == promRow) {
                            addMove(out, from, to, 'q', ep); addMove(out, from, to, 'r', ep);
                            addMove(out, from, to, 'b', ep); addMove(out, from, to, 'n', ep);
                        } else addMove(out, from, to, 0, ep);
                    }
                }
            } else if (t == 'n') {
                static const int k[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
                for (auto& d : k) {
                    int rr = r + d[0], ff = f + d[1];
                    if (!in_bounds(rr, ff)) continue;
                    int to = sq(rr, ff);
                    if (pos.b[to] == '.' || is_white_piece(pos.b[to]) != white) addMove(out, from, to);
                }
            } else if (t == 'b') {
                static const int d[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
                addSlide(out, from, d, 4, white);
            } else if (t == 'r') {
                static const int d[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
                addSlide(out, from, d, 4, white);
            } else if (t == 'q') {
                static const int d[8][2] = {{-1,-1},{-1,1},{1,-1},{1,1},{-1,0},{1,0},{0,-1},{0,1}};
                addSlide(out, from, d, 8, white);
            } else if (t == 'k') {
                static const int k[8][2] = {{-1,-1},{-1,0},{-1,1},{0,-1},{0,1},{1,-1},{1,0},{1,1}};
                for (auto& d : k) {
                    int rr = r + d[0], ff = f + d[1];
                    if (!in_bounds(rr, ff)) continue;
                    int to = sq(rr, ff);
                    if (pos.b[to] == '.' || is_white_piece(pos.b[to]) != white) addMove(out, from, to);
                }
                if (white) {
                    int e1 = sq(7,4), f1 = sq(7,5), g1 = sq(7,6), d1 = sq(7,3), c1 = sq(7,2), b1 = sq(7,1);
                    if (from == e1 && pos.castle_wk && pos.b[f1] == '.' && pos.b[g1] == '.' &&
                        !isSquareAttacked(e1, false) && !isSquareAttacked(f1, false) && !isSquareAttacked(g1, false)) addMove(out, from, g1, 0, false, true);
                    if (from == e1 && pos.castle_wq && pos.b[d1] == '.' && pos.b[c1] == '.' && pos.b[b1] == '.' &&
                        !isSquareAttacked(e1, false) && !isSquareAttacked(d1, false) && !isSquareAttacked(c1, false)) addMove(out, from, c1, 0, false, true);
                } else {
                    int e8 = sq(0,4), f8 = sq(0,5), g8 = sq(0,6), d8 = sq(0,3), c8 = sq(0,2), b8 = sq(0,1);
                    if (from == e8 && pos.castle_bk && pos.b[f8] == '.' && pos.b[g8] == '.' &&
                        !isSquareAttacked(e8, true) && !isSquareAttacked(f8, true) && !isSquareAttacked(g8, true)) addMove(out, from, g8, 0, false, true);
                    if (from == e8 && pos.castle_bq && pos.b[d8] == '.' && pos.b[c8] == '.' && pos.b[b8] == '.' &&
                        !isSquareAttacked(e8, true) && !isSquareAttacked(d8, true) && !isSquareAttacked(c8, true)) addMove(out, from, c8, 0, false, true);
                }
            }
        }
    }

    void applyNoHistory(const Move& m) {
        char moving = pos.b[m.from];
        char captured = pos.b[m.to];
        bool white = is_white_piece(moving);

        pos.ep_square = -1;
        if (piece_type(moving) == 'p' || captured != '.' || m.en_passant) pos.halfmove_clock = 0;
        else pos.halfmove_clock++;

        // Update castling rights based on moving or captured rook/king.
        if (moving == 'K') { pos.castle_wk = false; pos.castle_wq = false; }
        if (moving == 'k') { pos.castle_bk = false; pos.castle_bq = false; }
        if (m.from == sq(7,0) || m.to == sq(7,0)) pos.castle_wq = false;
        if (m.from == sq(7,7) || m.to == sq(7,7)) pos.castle_wk = false;
        if (m.from == sq(0,0) || m.to == sq(0,0)) pos.castle_bq = false;
        if (m.from == sq(0,7) || m.to == sq(0,7)) pos.castle_bk = false;

        pos.b[m.to] = moving;
        pos.b[m.from] = '.';

        if (m.en_passant) {
            int cap = white ? m.to + 8 : m.to - 8;
            if (cap >= 0 && cap < 64) pos.b[cap] = '.';
        }

        if (m.castle) {
            if (moving == 'K' && m.to == sq(7,6)) { pos.b[sq(7,5)] = 'R'; pos.b[sq(7,7)] = '.'; }
            if (moving == 'K' && m.to == sq(7,2)) { pos.b[sq(7,3)] = 'R'; pos.b[sq(7,0)] = '.'; }
            if (moving == 'k' && m.to == sq(0,6)) { pos.b[sq(0,5)] = 'r'; pos.b[sq(0,7)] = '.'; }
            if (moving == 'k' && m.to == sq(0,2)) { pos.b[sq(0,3)] = 'r'; pos.b[sq(0,0)] = '.'; }
        }

        if (m.promotion) pos.b[m.to] = white ? (char)std::toupper(m.promotion) : m.promotion;

        if (piece_type(moving) == 'p' && std::abs(row_of(m.to) - row_of(m.from)) == 2) {
            pos.ep_square = sq((row_of(m.to) + row_of(m.from)) / 2, file_of(m.from));
        }

        if (!pos.white_to_move) pos.fullmove_number++;
        pos.white_to_move = !pos.white_to_move;
    }

    void updateStatus() {
        auto moves = legalMoves();
        int k = kingSquare(pos.white_to_move);
        bool inCheck = k >= 0 && isSquareAttacked(k, !pos.white_to_move);
        if (moves.empty()) {
            if (inCheck) message = trSide(pos.white_to_move) + tr(" is checkmated.");
            else message = tr("Stalemate.");
        } else if (inCheck) {
            // A dedicated, loud message: "CHECK! - Black to move."
            message = tr("CHECK!") + " - " + trSide(pos.white_to_move) + " " + tr(" to move.");
        } else {
            message = trSide(pos.white_to_move) + " " + tr("to move.");
        }
    }

    // Loads a position from FEN (used by the training lessons). Missing
    // trailing fields fall back to sensible defaults.
    bool loadFen(const std::string& fen) {
        reset();
        pos.b.fill('.');  // start from a blank board, not the initial position
        std::istringstream ss(fen);
        std::string board, side, castling = "-", ep = "-";
        int half = 0, full = 1;
        ss >> board >> side;
        if (ss >> castling) {
            if (ss >> ep) {
                if (!(ss >> half)) half = 0;
                else ss >> full;
            }
        }
        std::vector<std::string> ranks;
        std::string cur;
        for (char c : board) {
            if (c == '/') { ranks.push_back(cur); cur.clear(); }
            else cur += c;
        }
        ranks.push_back(cur);
        if (ranks.size() != 8) return false;
        for (int r = 0; r < 8; ++r) {
            int f = 0;
            for (char c : ranks[r]) {
                if (std::isdigit((unsigned char)c)) {
                    f += c - '0';
                    continue;
                }
                if (!strchr("pnbrqkPNBRQK", c)) return false;
                if (f > 7) return false;
                pos.b[sq(r, f)] = c;
                f++;
            }
            if (f != 8) return false;
        }
        pos.white_to_move = (side != "b");
        pos.castle_wk = castling.find('K') != std::string::npos;
        pos.castle_wq = castling.find('Q') != std::string::npos;
        pos.castle_bk = castling.find('k') != std::string::npos;
        pos.castle_bq = castling.find('q') != std::string::npos;
        pos.ep_square = (ep.size() == 2) ? parse_square(ep) : -1;
        pos.halfmove_clock = std::max(0, half);
        pos.fullmove_number = std::max(1, full);
        invalidateDerived();
        return true;
    }
};

// Position score reported by the engine on its "info" lines. Values are
// relative to the side that was on move when the search started.
struct SearchEval {
    bool valid = false;
    bool mate = false;
    int value = 0;  // centipawns, or mate distance in plies (Stockfish sign)
};

// One step of a scripted exercise: the move the player has to play, the
// scripted answer of the opponent and the explanation for that step.
struct TrainStep {
    std::string move;   // "e2e4"
    std::string reply;  // "e7e5" (may be empty: the opponent has no move)
    std::string note;   // explanation shown to the player
};

// One training exercise from data/lessons.json.
struct TrainingTask {
    int level = 1;
    std::string type;    // "mate1" | "sequence"
    std::string fen;     // "start" uses the standard initial position
    std::string title;   // name of the exercise
    std::string text;    // instruction shown to the player
    std::vector<TrainStep> steps;
};

static std::string g_embedded_engine_path;  // set by setup_embedded_assets()
static const EmbeddedAsset* findEmbeddedAsset(const char* name);
static bool writeBinaryFile(const std::string& path, const unsigned char* data, unsigned int size, bool executable);
static bool fileIsExecutable(const std::string& path);

class UciEngine {
public:
    ~UciEngine() { stop(); }

    bool available(const std::string& path) const { return access(path.c_str(), X_OK) == 0; }

    // Note: access(X_OK) succeeds for root even without the exec bit, so a
    // failed exec (noexec mount) is only detected through the child's exit.
    bool tryStartAt(const std::string& path, std::string& err) {
        append_engine_log("--- engine start requested at " + path + " ---");
        if (!available(path)) {
            err = "No executable UCI engine found at " + path;
            append_engine_log(err);
            return false;
        }
        int inpipe[2], outpipe[2];
        if (pipe(inpipe) != 0 || pipe(outpipe) != 0) { err = "pipe() failed"; append_engine_log(err); return false; }
        child = fork();
        if (child == 0) {
            dup2(inpipe[0], STDIN_FILENO);
            dup2(outpipe[1], STDOUT_FILENO);
            dup2(outpipe[1], STDERR_FILENO);
            close(inpipe[0]); close(inpipe[1]); close(outpipe[0]); close(outpipe[1]);
            execl(path.c_str(), path.c_str(), (char*)nullptr);
            dprintf(STDERR_FILENO, "exec failed for %s: errno=%d %s\n", path.c_str(), errno, strerror(errno));
            _exit(127);
        }
        close(inpipe[0]); close(outpipe[1]);
        write_fd = inpipe[1]; read_fd = outpipe[0];
        if (child < 0) { err = "fork() failed"; append_engine_log(err); return false; }
        append_engine_log("child pid=" + std::to_string((long long)child));

        sendLine("uci");
        if (!waitForTokenOrExit("uciok", 20000, err)) {
            if (err.empty()) err = "Engine did not answer uciok. See data/engine.log.";
            append_engine_log(err);
            stop();
            return false;
        }
        sendLine("setoption name Threads value 1");
        sendLine("setoption name Hash value 16");
        sendLine("setoption name Ponder value false");
        sendLine("setoption name MultiPV value 1");
        sendLine("isready");
        if (!waitForToken("readyok", 15000)) { err = "Engine did not answer readyok. See data/engine.log."; append_engine_log(err); stop(); return false; }
        sendLine("ucinewgame");
        sendLine("isready");
        waitForToken("readyok", 15000);
        configuredElo = -1;
        append_engine_log("engine initialized successfully");
        return true;
    }

    bool ensureStarted(const std::string& path, std::string& err) {
        if (child > 0) return true;
        if (tryStartAt(path, err)) return true;
        // The preferred location may sit on a filesystem that refuses to
        // execute files (noexec). Fall back to other writable locations.
        const EmbeddedAsset* sf = findEmbeddedAsset("stockfish");
        if (!sf || sf->size == 0) return false;
        std::vector<std::string> alts{"/var/tmp/kindlechess-stockfish", "/tmp/kindlechess-stockfish2", home_dir() + "/bin/stockfish"};
        for (const auto& alt : alts) {
            if (alt == path) continue;
            struct stat st{};
            if (stat(alt.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size != (off_t)sf->size) continue;  // user engine
            if (!writeBinaryFile(alt, sf->data, sf->size, true) || !fileIsExecutable(alt)) continue;
            append_engine_log("falling back to " + alt);
            if (tryStartAt(alt, err)) {
                g_embedded_engine_path = alt;
                return true;
            }
        }
        return false;
    }

    std::string bestMove(const std::string& path, const std::vector<std::string>& moves, int movetimeMs, int targetElo, std::string& err) {
        if (!ensureStarted(path, err)) return "";
        configureStrength(targetElo);
        std::ostringstream poscmd;
        poscmd << "position startpos";
        if (!moves.empty()) {
            poscmd << " moves";
            for (const auto& m : moves) poscmd << ' ' << m;
        }
        sendLine(poscmd.str());
        sendLine("go movetime " + std::to_string(movetimeMs));
        std::string line;
        int timeout = std::max(3000, movetimeMs + 8000);
        long start = nowMs();
        while (nowMs() - start < timeout) {
            // Fail fast when the engine process dies mid-search.
            if (child > 0) {
                int status = 0;
                pid_t dead = waitpid(child, &status, WNOHANG);
                if (dead == child) {
                    child = -1;
                    err = "Engine process exited unexpectedly (status " + std::to_string(status) + ").";
                    append_engine_log(err);
                    return "";
                }
            }
            if (!readLine(line, 250)) continue;
            // Only protocol-relevant lines are logged; the "info" flood would
            // make every search crawl on the Kindle's slow storage.
            if (line.rfind("info ", 0) != 0) append_engine_log("<< " + line);
            parseScoreInfo(line);
            if (line.rfind("bestmove ", 0) == 0) {
                std::istringstream ss(line);
                std::string tag, mv;
                ss >> tag >> mv;
                append_engine_log("bestmove accepted: " + mv);
                return mv == "(none)" ? "" : mv;
            }
        }
        err = "Engine timed out waiting for bestmove. See data/engine.log.";
        append_engine_log(err);
        return "";
    }

    SearchEval lastEval;

    // Extracts "score cp N" / "score mate N" from a Stockfish info line.
    // The deepest reported line wins, so later calls overwrite earlier ones.
    void parseScoreInfo(const std::string& line) {
        if (line.rfind("info ", 0) != 0) return;
        if (line.find(" score ") == std::string::npos) return;
        if (line.find("lowerbound") != std::string::npos || line.find("upperbound") != std::string::npos) return;
        size_t mp = line.find("multipv ");
        if (mp != std::string::npos) {
            // "multipv " is 8 characters: +9 read "score ..." and atoi()
            // returned 0, so every score line was rejected and the
            // evaluation display never showed anything.
            int pv = std::atoi(line.c_str() + mp + 8);
            if (pv != 1) return;
        }
        size_t p = line.find(" score ");
        std::istringstream ss(line.substr(p + 7));
        std::string kind;
        int v = 0;
        if (!(ss >> kind >> v)) return;
        if (kind == "cp") {
            lastEval.valid = true;
            lastEval.mate = false;
            lastEval.value = v;
        } else if (kind == "mate") {
            lastEval.valid = true;
            lastEval.mate = true;
            lastEval.value = v;
        }
    }

    void stop() {
        if (child > 0) {
            append_engine_log("stopping engine pid=" + std::to_string((long long)child));
            sendLine("quit");
            waitForExit(500);
            if (child > 0) {
                kill(child, SIGTERM);
                waitForExit(500);
            }
            if (child > 0) {
                kill(child, SIGKILL);
                waitForExit(500);
            }
        }
        if (write_fd >= 0) close(write_fd);
        if (read_fd >= 0) close(read_fd);
        child = -1; write_fd = -1; read_fd = -1;
        inBuf.clear();
        configuredElo = -1;
    }

private:
    pid_t child = -1;
    int write_fd = -1;
    int read_fd = -1;
    std::string inBuf;      // bytes read from the pipe not yet forming a line
    int configuredElo = -1; // last strength sent to the engine (skip redundant handshakes)

    void configureStrength(int targetElo) {
        int elo = std::max(250, std::min(3000, targetElo));
        if (elo == configuredElo) return;
        configuredElo = elo;
        if (elo >= kUciEloFloor) {
            // Stockfish can hit this rating exactly through UCI_Elo.
            sendLine("setoption name UCI_Elo value " + std::to_string(std::min(3190, elo)));
            sendLine("setoption name UCI_LimitStrength value true");
        } else {
            // Stockfish refuses UCI_Elo values below 1320. Below that floor the
            // weakest skill level is used instead; the shortened thinking time
            // (see engineMovetimeForElo) keeps the effective strength down.
            sendLine("setoption name Skill Level value 0");
            sendLine("setoption name UCI_LimitStrength value false");
        }
        sendLine("isready");
        waitForToken("readyok", 5000);
    }

    static long nowMs() {
        struct timeval tv{};
        gettimeofday(&tv, nullptr);
        return tv.tv_sec * 1000L + tv.tv_usec / 1000L;
    }

    void waitForExit(int timeoutMs) {
        if (child <= 0) return;
        long end = nowMs() + timeoutMs;
        while (nowMs() < end) {
            int status = 0;
            pid_t r = waitpid(child, &status, WNOHANG);
            if (r == child) {
                append_engine_log("engine exited status=" + std::to_string(status));
                child = -1;
                return;
            }
            usleep(50000);
        }
    }

    bool sendLine(const std::string& s) {
        if (write_fd < 0) return false;
        append_engine_log(">> " + s);
        std::string out = s + "\n";
        return write(write_fd, out.c_str(), out.size()) == (ssize_t)out.size();
    }

    bool readLine(std::string& line, int timeoutMs) {
        // Serve complete lines buffered from earlier chunked reads.
        for (;;) {
            size_t nl = inBuf.find('\n');
            if (nl != std::string::npos) {
                line = inBuf.substr(0, nl);
                inBuf.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return true;
            }
            fd_set set; FD_ZERO(&set); FD_SET(read_fd, &set);
            struct timeval tv{}; tv.tv_sec = timeoutMs / 1000; tv.tv_usec = (timeoutMs % 1000) * 1000;
            int r = select(read_fd + 1, &set, nullptr, nullptr, &tv);
            if (r <= 0) { line.clear(); return false; }  // slice timed out
            char buf[4096];
            ssize_t n = read(read_fd, buf, sizeof(buf));
            if (n <= 0) {
                append_engine_log("engine pipe closed while reading");
                if (!inBuf.empty()) { line = inBuf; inBuf.clear(); return true; }
                line.clear();
                return false;
            }
            inBuf.append(buf, (size_t)n);
        }
    }

    bool waitForToken(const std::string& token, int timeoutMs) {
        std::string line;
        long start = nowMs();
        while (nowMs() - start < timeoutMs) {
            if (readLine(line, 250)) {
                append_engine_log("<< " + line);
                if (line.find(token) != std::string::npos) return true;
            }
        }
        append_engine_log("timeout waiting for token=" + token);
        return false;
    }

    // Like waitForToken, but also fails fast when the engine process dies
    // (e.g. exec failed on a noexec mount) and surfaces the reason.
    bool waitForTokenOrExit(const std::string& token, int timeoutMs, std::string& childErr) {
        std::string line;
        long start = nowMs();
        while (nowMs() - start < timeoutMs) {
            int status = 0;
            pid_t dead = (child > 0) ? waitpid(child, &status, WNOHANG) : -1;
            if (dead == child) {
                child = -1;
                childErr = "Engine process exited immediately (status " + std::to_string(status) +
                           "). The filesystem holding it may not allow execution.";
                append_engine_log(childErr);
                return false;
            }
            if (readLine(line, 250)) {
                append_engine_log("<< " + line);
                if (line.find("exec failed") != std::string::npos) {
                    childErr = "Engine could not be executed. The filesystem holding it may not allow execution (noexec).";
                    append_engine_log(childErr);
                    return false;
                }
                if (line.find(token) != std::string::npos) return true;
            }
        }
        append_engine_log("timeout waiting for token=" + token);
        return false;
    }
};

struct RectButton {
    std::string label;   // what is drawn (translated)
    int x = 0, y = 0, w = 0, h = 0;
    std::string key;     // stable English identifier for tap handlers
};

// Language-independent identity of a button: the key when present, else the label.
static std::string buttonKey(const RectButton& b) {
    return b.key.empty() ? b.label : b.key;
}

enum class EngineMode { Off, Black, White };

struct App {
    App() {
        for (int i = 0; i < (int)engineElos.size(); ++i)
            if (engineElos[i] == kDefaultEngineElo) engineEloIndex = i;
    }

    GtkWidget* window = nullptr;
    GtkWidget* area = nullptr;
    ChessGame game;
    UciEngine engine;
    std::vector<RectButton> buttons;
    int selected = -1;
    bool flipped = false;
    EngineMode engineMode = EngineMode::Black;
    int engineEloIndex = 3;
    std::vector<int> engineElos{250, 500, 750, 1000, 1250, 1500, 1750, 2000, 2250, 2500, 2750, 3000};
    std::string uiStatus;
    // Latest engine evaluation, normalized White-positive ("eval: +0.35 ...").
    std::string evalText;
    int pendingFrom = -1;
    int pendingTo = -1;

    bool showSettings = false;
    int settingsPage = 0; // 0 main, 1 save/load
    bool confirmNew = false;
    // Win/loss stats per difficulty bucket (easy / medium / hard -> W L D)
    int statsE[3] = {0, 0, 0};
    int statsM[3] = {0, 0, 0};
    int statsH[3] = {0, 0, 0};

    // Game archive (history page)
    int historyPage = 0;
    std::vector<std::string> historyFiles;

    // Training mode
    bool trainMode = false;
    bool showTrainPicker = false;
    int trainLevel = 1;
    bool trainDone[7] = {false, false, false, false, false, false, false};
    std::vector<TrainingTask> trainTasks;
    size_t trainTaskIdx = 0;
    size_t trainStepIdx = 0;      // step inside a scripted exercise
    int trainWrongTries = 0;      // wrong tries: from the second on the
                                   // target square is marked
    guint trainReplyTimer = 0;    // scripted answer of the opponent
    std::string trainPendingReply;
    bool showTrainDone = false;   // lesson finished: "Try again" / "Next"
    std::vector<RectButton> trainButtons;

    // Player profiles
    bool showProfilePicker = false;
    std::vector<std::string> profileList;
    bool showKeyboard = false;
    std::string kbBuffer;
    std::vector<RectButton> kbButtons;

    bool showGameOver = false;
    std::string gameOverText;
    bool resigned = false;
    std::string resignedMessage;
    bool confirmResign = false;

    // Human win/loss/draw record, persisted across sessions. Only engine
    // games are counted (see scoreLine).
    int scoreW = 0, scoreL = 0, scoreD = 0;

    bool confirmMoves = false;
    bool showMoveConfirm = false;
    int confirmFrom = -1;
    int confirmTo = -1;
    char confirmPromotion = 0;

    bool reviewMode = false;
    int reviewPly = 0;
    std::vector<RectButton> reviewButtons;
    std::vector<RectButton> hintButtons;

    int hintFrom = -1;
    int hintTo = -1;

    bool showCoordinates = true;
    // The recent-moves ticker is hidden by default so the board gets the
    // extra vertical space; enable it again in Settings.
    bool showMoveList = false;
    // Three steps smaller than the original 40: keeps labels compact so the
    // toolbar, ticker and hint button all fit on one row.
    int uiFontSize = 34;
    bool pieceImagesLoaded = false;
    // 0 = Cburnett (default), 1 = Classic line-art, 2 = Detailed.
    int pieceSet = 0;
    std::array<GdkPixbuf*, 128> pieceImages{};
    std::array<GdkPixbuf*, 128> pieceImagesInverted{};
    // 0 = Auto (flip when the human plays Black), 1 = Off, 2 = On.
    int flipMode = 0;

    std::vector<RectButton> overlayButtons;
};

static App app;

static int clampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

static int settingsFontSize() {
    // Settings text intentionally runs larger than the board/status UI.
    return clampInt(app.uiFontSize + 20, 28, 64);
}

static const char* pieceSetAssetName(int set) {
    if (set == 1) return "default";
    if (set == 2) return "custom";
    return "cburnett";
}

static std::string pieceSetLabel() {
    if (app.pieceSet == 1) return "Classic";
    if (app.pieceSet == 2) return "Detailed";
    return "Cburnett";
}

static std::string flipModeLabel() {
    if (app.flipMode == 1) return tr("Off");
    if (app.flipMode == 2) return tr("On");
    return tr("Auto");
}

// Resolves the flip setting: Auto mirrors the board whenever the human plays
// Black, so their pieces always start at the bottom of the screen.
static void applyBoardOrientation() {
    if (app.flipMode == 1) app.flipped = false;
    else if (app.flipMode == 2) app.flipped = true;
    else app.flipped = (app.engineMode == EngineMode::White);
}

static bool fileContainsDarkModeToken(const std::string& path) {
    std::ifstream f(path.c_str());
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        std::string l = line;
        std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c){ return (char)std::tolower(c); });
        if ((l.find("dark") != std::string::npos || l.find("night") != std::string::npos || l.find("invert") != std::string::npos) &&
            (l.find("true") != std::string::npos || l.find("=1") != std::string::npos || l.find(":1") != std::string::npos || l.find("on") != std::string::npos)) {
            return true;
        }
    }
    return false;
}

static bool detectKindleDarkMode() {
    // Kindle firmware does not expose a stable public homebrew API for dark-mode
    // state. Check a few common preference locations and fall back to manual mode.
    const char* env = std::getenv("KINDLECHESS_DARK_MODE");
    if (env && (*env == '1' || std::strcmp(env, "true") == 0 || std::strcmp(env, "on") == 0)) return true;
    std::vector<std::string> paths{
        "/var/local/java/prefs/com.amazon.ebook.framework/prefs",
        "/var/local/java/prefs/com.amazon.ebook.booklet.reader/reader.pref",
        "/var/local/system/darkmode",
        "/var/local/system/nightmode"
    };
    for (const auto& path : paths) if (fileContainsDarkModeToken(path)) return true;
    return false;
}

static bool shouldInvertPieceImages() {
    return detectKindleDarkMode();
}

static void ensure_data_dir() {
    mkdirs(data_root());
}

static void ensure_games_dir() {
    ensure_data_dir();
    mkdirs(games_dir());
}

static void ensure_slots_dir() {
    ensure_data_dir();
    mkdirs(slots_dir());
}

static std::string nowTimestampForFile() {
    std::time_t t = std::time(nullptr);
    std::tm* tm = std::localtime(&t);
    char buf[64];
    if (tm) std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", tm);
    else std::snprintf(buf, sizeof(buf), "%ld", (long)t);
    return buf;
}

static std::string todayForPGN() {
    std::time_t t = std::time(nullptr);
    std::tm* tm = std::localtime(&t);
    char buf[32];
    if (tm) std::strftime(buf, sizeof(buf), "%Y.%m.%d", tm);
    else std::snprintf(buf, sizeof(buf), "????.??.??");
    return buf;
}

static void saveAppSettings() {
    ensure_data_dir();
    std::ofstream f(settings_path().c_str());
    if (!f) return;
    f << "KINDLECHESS_SETTINGS 1\n";
    f << "ui_font_size=" << app.uiFontSize << "\n";
    f << "show_coordinates=" << (app.showCoordinates ? 1 : 0) << "\n";
    f << "show_move_list=" << (app.showMoveList ? 1 : 0) << "\n";
    f << "engine_mode=" << (app.engineMode == EngineMode::Off ? 0 : (app.engineMode == EngineMode::Black ? 1 : 2)) << "\n";
    f << "engine_elo=" << app.engineElos[clampInt(app.engineEloIndex, 0, (int)app.engineElos.size() - 1)] << "\n";
    f << "confirm_moves=" << (app.confirmMoves ? 1 : 0) << "\n";
    f << "piece_set=" << app.pieceSet << "\n";
    f << "flip_mode=" << app.flipMode << "\n";
    f << "score_w=" << app.scoreW << "\n";
    f << "score_l=" << app.scoreL << "\n";
    f << "score_d=" << app.scoreD << "\n";
    f << "stats_e=" << app.statsE[0] << "," << app.statsE[1] << "," << app.statsE[2] << "\n";
    f << "stats_m=" << app.statsM[0] << "," << app.statsM[1] << "," << app.statsM[2] << "\n";
    f << "stats_h=" << app.statsH[0] << "," << app.statsH[1] << "," << app.statsH[2] << "\n";
    f << "train_mate=" << (app.trainDone[0] ? 1 : 0) << "\n";
    f << "train_open=" << (app.trainDone[1] ? 1 : 0) << "\n";
    f << "train_tact=" << (app.trainDone[2] ? 1 : 0) << "\n";
    f << "train_mid=" << (app.trainDone[3] ? 1 : 0) << "\n";
    f << "train_end=" << (app.trainDone[4] ? 1 : 0) << "\n";
    f << "train_gambit=" << (app.trainDone[5] ? 1 : 0) << "\n";
    f << "train_adv=" << (app.trainDone[6] ? 1 : 0) << "\n";
    f << "language=" << g_language << "\n";
}

static void loadAppSettings() {
    std::ifstream f(settings_path().c_str());
    if (!f) return;
    bool sawMateKey = false;
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        int n = std::atoi(val.c_str());
        if (key == "ui_font_size") app.uiFontSize = clampInt(n, 14, 50);
        else if (key == "show_coordinates") app.showCoordinates = n != 0;
        else if (key == "show_move_list") app.showMoveList = n != 0;
        else if (key == "engine_mode") app.engineMode = (n == 1 ? EngineMode::Black : (n == 2 ? EngineMode::White : EngineMode::Off));
        else if (key == "engine_elo") {
            int best = 0;
            for (int i = 1; i < (int)app.engineElos.size(); ++i)
                if (std::abs(app.engineElos[i] - n) < std::abs(app.engineElos[best] - n)) best = i;
            app.engineEloIndex = best;
        }
        else if (key == "confirm_moves") app.confirmMoves = n != 0;
        else if (key == "piece_set") app.pieceSet = clampInt(n, 0, 2);
        else if (key == "flip_mode") app.flipMode = clampInt(n, 0, 2);
        else if (key == "score_w") app.scoreW = std::max(0, n);
        else if (key == "score_l") app.scoreL = std::max(0, n);
        else if (key == "score_d") app.scoreD = std::max(0, n);
        else if (key == "stats_e") std::sscanf(val.c_str(), "%d,%d,%d", &app.statsE[0], &app.statsE[1], &app.statsE[2]);
        else if (key == "stats_m") std::sscanf(val.c_str(), "%d,%d,%d", &app.statsM[0], &app.statsM[1], &app.statsM[2]);
        else if (key == "stats_h") std::sscanf(val.c_str(), "%d,%d,%d", &app.statsH[0], &app.statsH[1], &app.statsH[2]);
        else if (key == "train_mate") { app.trainDone[0] = n != 0; sawMateKey = true; }
        else if (key == "train_open") app.trainDone[1] = n != 0;
        else if (key == "train_tact") app.trainDone[2] = n != 0;
        else if (key == "train_mid") app.trainDone[3] = n != 0;
        else if (key == "train_end") app.trainDone[4] = n != 0;
        else if (key == "train_gambit") app.trainDone[5] = n != 0;
        else if (key == "train_adv") app.trainDone[6] = n != 0;
        // Older settings files numbered the levels differently: the old
        // "train_3" was the mate-in-one level, which is now level 1.
        else if (key == "train_3" && !sawMateKey) app.trainDone[0] = n != 0;
        else if (key == "language") g_language = clampInt(n, 0, 1);
    }
}

static std::string engine_path() {
    const char* e = std::getenv("KINDLECHESS_ENGINE");
    if (e && *e && access(e, X_OK) == 0) return e;
    if (!g_embedded_engine_path.empty()) return g_embedded_engine_path;
    return home_dir() + "/bin/stockfish";
}

static bool engineShouldMove() {
    if (app.reviewMode || app.trainMode) return false;
    if (app.showMoveConfirm) return false;
    if (app.resigned) return false;
    if (app.engineMode == EngineMode::Off) return false;
    if (app.game.whiteToMove() && app.engineMode == EngineMode::White) return true;
    if (!app.game.whiteToMove() && app.engineMode == EngineMode::Black) return true;
    return false;
}

static std::string engineModeLabel() {
    if (app.engineMode == EngineMode::Off) return tr("Engine: ") + tr("Off");
    if (app.engineMode == EngineMode::Black) return tr("Engine: ") + tr("Black");
    return tr("Engine: ") + tr("White");
}

static int currentEngineElo() {
    return app.engineElos[clampInt(app.engineEloIndex, 0, (int)app.engineElos.size() - 1)];
}

static int engineMovetimeForElo(int elo) {
    // The user sees Elo, not milliseconds. Internally this bounds Stockfish thinking time
    // so the Kindle remains responsive and battery-friendly.
    if (elo >= kUciEloFloor) return clampInt(elo, kUciEloFloor, 3000);
    // Under the UCI_Elo floor the engine runs at Skill Level 0, so the search is
    // shortened as well to keep the played strength close to the requested rating.
    return clampInt(elo * 3 / 4, 200, 1000);
}

static bool gameSetupLocked() {
    return !app.game.uciMoves().empty();
}

// ---------------------------------------------------------------------------
// Win/loss record (human vs engine)
// ---------------------------------------------------------------------------

static std::string scoreText() {
    std::ostringstream os;
    os << tr("Score: ") << app.scoreW << "W " << app.scoreL << "L " << app.scoreD << "D";
    return os.str();
}

// Score for the status areas: hidden in human-vs-human games.
static std::string scoreLine() {
    return app.engineMode == EngineMode::Off ? "" : scoreText();
}

// Human result for a PGN result token: 1 win, 0 loss, 2 draw, -1 not countable.
static int humanResultFor(const std::string& result) {
    if (app.engineMode == EngineMode::Off) return -1;
    bool humanWhite = (app.engineMode == EngineMode::Black);  // engine plays Black
    if (result == "1-0") return humanWhite ? 1 : 0;
    if (result == "0-1") return humanWhite ? 0 : 1;
    if (result == "1/2-1/2") return 2;
    return -1;
}

static int eloBucket(int elo) {
    return elo <= 500 ? 0 : (elo <= 1000 ? 1 : 2);
}

static void countScore(int humanResult) {
    if (humanResult == 1) app.scoreW++;
    else if (humanResult == 0) app.scoreL++;
    else if (humanResult == 2) app.scoreD++;
    else return;
    // Per-difficulty bucket (easy / medium / hard) for the history page.
    int idx = eloBucket(currentEngineElo());
    int pos = humanResult == 1 ? 0 : (humanResult == 0 ? 1 : 2);
    (idx == 0 ? app.statsE : idx == 1 ? app.statsM : app.statsH)[pos]++;
    saveAppSettings();
}

static std::string exportPGN();  // archives the finished game (Đợt 6)

// The PGN result as it should be exported, honouring a resignation.
static std::string currentGameResult() {
    if (app.resigned) return app.game.whiteToMove() ? "0-1" : "1-0";
    return app.game.resultString();
}

static bool updateGameOverPopup() {
    std::string msg = app.game.gameOverMessage();
    if (!msg.empty()) {
        app.showGameOver = true;
        app.gameOverText = msg;
        app.selected = -1;
        app.pendingFrom = app.pendingTo = -1;
        app.showMoveConfirm = false;
        // Count the finished game exactly once, even across restarts, and
        // archive it automatically into the profile's game folder.
        if (!app.game.scored) {
            app.game.scored = true;
            countScore(humanResultFor(currentGameResult()));
            app.game.save();
            exportPGN();
        }
        return true;
    }
    app.showGameOver = false;
    app.gameOverText.clear();
    return false;
}

// Archives the finished game into the profile's PGN folder.
static std::string exportPGN() {
    ensure_games_dir();
    std::string file = games_dir() + "/game-" + nowTimestampForFile() + ".pgn";
    std::ofstream f(file.c_str());
    if (!f) return tr("Could not export PGN.");

    std::string result = currentGameResult();
    f << "[Event \"KindleChess\"]\n";
    f << "[Site \"Kindle Paperwhite\"]\n";
    f << "[Date \"" << todayForPGN() << "\"]\n";
    f << "[Round \"-\"]\n";
    f << "[White \"White\"]\n";
    f << "[Black \"Black\"]\n";
    if (app.engineMode != EngineMode::Off) {
        int wElo = app.engineMode == EngineMode::White ? currentEngineElo() : 0;
        int bElo = app.engineMode == EngineMode::Black ? currentEngineElo() : 0;
        f << "[WhiteElo \"" << (wElo ? std::to_string(wElo) : "-") << "\"]\n";
        f << "[BlackElo \"" << (bElo ? std::to_string(bElo) : "-") << "\"]\n";
        int hr = humanResultFor(result);
        f << "[HumanResult \"" << (hr == 1 ? "win" : hr == 0 ? "loss" : hr == 2 ? "draw" : "-") << "\"]\n";
    }
    f << "[Result \"" << result << "\"]\n\n";

    auto sans = app.game.sanMoveList();
    int chars = 0;
    for (size_t i = 0; i < sans.size(); ++i) {
        std::ostringstream token;
        if (i % 2 == 0) token << (i / 2 + 1) << ". ";
        token << sans[i] << ' ';
        std::string t = token.str();
        if (chars + (int)t.size() > 78) { f << "\n"; chars = 0; }
        f << t;
        chars += (int)t.size();
    }
    if (chars + (int)result.size() + 1 > 78) f << "\n";
    f << result << "\n";
    return tr("PGN saved to ") + file;
}

// ---------------------------------------------------------------------------
// PGN import (history page): strips comments/variations/tags and replays the
// SAN moves best-effort by matching them against the legal moves.
// ---------------------------------------------------------------------------

static std::string stripSanMarks(const std::string& san) {
    std::string out;
    for (char c : san) if (c != '+' && c != '#' && c != '!' && c != '?') out += c;
    return out;
}

static bool isResultToken(const std::string& tok) {
    return tok == "1-0" || tok == "0-1" || tok == "1/2-1/2" || tok == "*";
}

static bool isMoveNumberToken(const std::string& tok) {
    if (tok.empty()) return false;
    if (!std::isdigit((unsigned char)tok[0])) return false;
    for (char c : tok) if (!std::isdigit((unsigned char)c) && c != '.') return false;
    return true;
}

// Loads a PGN file into the current game. Returns the number of plies
// replayed, or -1 when nothing could be loaded.
static void clearPendingMoveConfirm();
static void clearEvalState();

static int loadPgnFile(const std::string& path) {
    std::ifstream f(path.c_str());
    if (!f) return -1;
    std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

    // Strip {comments}, ;rest-of-line and (variations); keep everything else.
    std::string clean;
    bool inComment = false, skipEol = false;
    int depth = 0;
    for (char c : content) {
        if (skipEol) { if (c == '\n') skipEol = false; continue; }
        if (c == ';') { skipEol = true; continue; }
        if (inComment) { if (c == '}') inComment = false; continue; }
        if (c == '{') { inComment = true; continue; }
        if (c == '(') { depth++; continue; }
        if (c == ')') { if (depth > 0) depth--; continue; }
        if (depth > 0) continue;
        clean += c;
    }

    std::istringstream ss(clean);
    std::string tok;
    ChessGame tmp;
    int plies = 0;
    while (ss >> tok) {
        if (!tok.empty() && tok[0] == '[') continue;  // tag pair fragments
        if (!tok.empty() && tok[0] == '$') continue;  // NAG
        if (isResultToken(tok)) break;
        if (isMoveNumberToken(tok)) continue;
        std::string want = stripSanMarks(tok);
        bool matched = false;
        for (const auto& m : tmp.legalMoves()) {
            if (stripSanMarks(tmp.sanForMove(m)) == want) {
                tmp.makeMove(m.from, m.to, m.promotion);
                plies++;
                matched = true;
                break;
            }
        }
        if (!matched) break;  // best effort: stop at the first unknown token
    }
    if (plies == 0) return -1;
    tmp.clearHistory();
    tmp.scored = true;  // an imported position is never counted again
    app.game = tmp;
    app.game.save();
    clearEvalState();
    app.selected = -1;
    app.hintFrom = app.hintTo = -1;
    clearPendingMoveConfirm();
    app.resigned = false;
    app.resignedMessage.clear();
    app.confirmResign = false;
    updateGameOverPopup();
    app.showGameOver = false;  // reviewing an archived game: no popup
    return plies;
}

// One history list entry summary ("Thắng · 42 nước") parsed from the PGN.
static std::string pgnSummaryLine(const std::string& path, std::string* humanOut, int* pliesOut) {
    *humanOut = "-";
    *pliesOut = 0;
    std::ifstream f(path.c_str());
    if (!f) return "";
    std::string result, human, line, movetext;
    bool inComment = false;
    while (std::getline(f, line)) {
        std::string t = line;
        size_t p = t.find_first_not_of(" \t");
        if (p != std::string::npos && t[p] == '[') {
            if (t.rfind("[Result \"", 0) == 0) {
                size_t a = t.find('"', 9);
                size_t b = (a == std::string::npos) ? std::string::npos : t.find('"', a + 1);
                if (a != std::string::npos && b != std::string::npos) result = t.substr(a + 1, b - a - 1);
            } else if (t.rfind("[HumanResult \"", 0) == 0) {
                size_t a = t.find('"', 15);
                size_t b = (a == std::string::npos) ? std::string::npos : t.find('"', a + 1);
                if (a != std::string::npos && b != std::string::npos) human = t.substr(a + 1, b - a - 1);
            }
            continue;  // tag lines carry no moves
        }
        // movetext line: strip {comments} while copying
        std::string kept;
        for (char c : t) {
            if (inComment) { if (c == '}') inComment = false; continue; }
            if (c == '{') { inComment = true; continue; }
            kept += (c == ';') ? ' ' : c;
        }
        movetext += kept + ' ';
    }
    std::istringstream ss(movetext);
    std::string tok;
    int plies = 0;
    while (ss >> tok) {
        if (isResultToken(tok)) break;
        if (isMoveNumberToken(tok)) continue;
        if (!tok.empty() && tok[0] == '$') continue;
        plies++;
    }
    *humanOut = human;
    *pliesOut = plies;
    std::ostringstream os;
    if (human == "win") os << tr("Win");
    else if (human == "loss") os << tr("Loss");
    else if (human == "draw") os << tr("Draw");
    else os << "-";
    if (plies > 0) os << " · " << plies << " " << tr("plies");
    return os.str();
}

static std::string slotSummary(int n) {
    std::ifstream f(slot_path(n).c_str());
    if (!f) return tr("Slot ") + std::to_string(n) + ": " + tr("Empty");
    ChessGame tmp;
    if (!tmp.loadFrom(slot_path(n))) return tr("Slot ") + std::to_string(n) + ": " + tr("Invalid");
    std::ostringstream os;
    os << tr("Slot ") << n << ": " << tmp.uciMoves().size() << tr(" ply, ") << trSide(tmp.whiteToMove()) << tr(" to move");
    std::string over = tmp.gameOverMessage();
    if (!over.empty()) os << tr(" finished");
    return os.str();
}

static void saveSlot(int n) {
    ensure_slots_dir();
    app.game.saveTo(slot_path(n));
    app.uiStatus = tr("Saved to slot ") + std::to_string(n) + ".";
}

static void clearEvalState();

static bool loadSlot(int n) {
    ChessGame tmp;
    if (!tmp.loadFrom(slot_path(n))) {
        app.uiStatus = tr("Slot ") + std::to_string(n) + tr(" is empty or invalid.");
        return false;
    }
    app.game = tmp;
    app.game.save();
    app.selected = -1;
    app.pendingFrom = app.pendingTo = -1;
    app.showMoveConfirm = false;
    app.hintFrom = app.hintTo = -1;
    app.reviewMode = false;
    app.reviewPly = 0;
    app.resigned = false;
    app.resignedMessage.clear();
    app.confirmResign = false;
    clearEvalState();
    app.uiStatus = tr("Loaded slot ") + std::to_string(n) + ".";
    updateGameOverPopup();
    return true;
}

static void deleteSlot(int n) {
    unlink(slot_path(n).c_str());
    app.uiStatus = tr("Deleted slot ") + std::to_string(n) + ".";
}

static std::string hintMoveText() {
    if (app.hintFrom < 0 || app.hintTo < 0) return "";
    return tr("Hint: ") + square_name(app.hintFrom) + "-" + square_name(app.hintTo);
}

static std::string pieceShortName(char p) {
    bool white = is_white_piece(p);
    char t = piece_type(p);
    std::string out;
    out.push_back(white ? 'w' : 'b');
    out.push_back(t);
    return out;
}

static std::string pieceLongName(char p) {
    std::string color = is_white_piece(p) ? "white_" : "black_";
    switch (piece_type(p)) {
        case 'k': return color + "king";
        case 'q': return color + "queen";
        case 'r': return color + "rook";
        case 'b': return color + "bishop";
        case 'n': return color + "knight";
        case 'p': return color + "pawn";
    }
    return "";
}

static bool fileExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

static bool fileIsExecutable(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(path.c_str(), X_OK) == 0;
}

// Looks up an asset that is compiled into the binary.
static const EmbeddedAsset* findEmbeddedAsset(const char* name) {
    for (unsigned int i = 0; i < kindlechess_embedded_asset_count; ++i) {
        const EmbeddedAsset& asset = kindlechess_embedded_assets[i];
        if (std::string(asset.name) == name) return &asset;
    }
    return nullptr;
}

static std::string temp_dir() {
    const char* t = std::getenv("TMPDIR");
    if (t && *t) return t;
    return "/tmp";
}

static bool writeBinaryFile(const std::string& path, const unsigned char* data, unsigned int size, bool executable) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (size > 0) f.write(reinterpret_cast<const char*>(data), size);
    f.close();
    if (!f) return false;
    if (executable) chmod(path.c_str(), 0755);
    return true;
}

// Writes the engine that is compiled into the binary to disk, so that a single
// file is enough to run the game.
static void setup_embedded_assets() {
    // Folders where the user can drop their own artwork or engine.
    mkdirs(home_dir() + "/pieces/custom");
    mkdirs(home_dir() + "/pieces/default");

    if (kindlechess_embedded_asset_count == 0) return;

    std::string external = engine_path();
    if (fileIsExecutable(external)) return;

    const EmbeddedAsset* asset = findEmbeddedAsset("stockfish");
    if (!asset || asset->size == 0) return;
    std::string target = temp_dir() + "/kindlechess-stockfish";
    struct stat st{};
    bool unpacked = stat(target.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
                    st.st_size == (off_t)asset->size && access(target.c_str(), X_OK) == 0;
    if (!unpacked) {
        if (!writeBinaryFile(target, asset->data, asset->size, true) || !fileIsExecutable(target))
            return;
        append_engine_log("extracted embedded engine to " + target);
    }
    g_embedded_engine_path = target;
}

// Builds a pixbuf from artwork that is compiled into the binary.
static GdkPixbuf* pixbufFromEmbeddedAsset(const std::string& name) {
    const EmbeddedAsset* asset = findEmbeddedAsset(name.c_str());
    if (!asset || asset->size == 0) return nullptr;
    GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
    if (!loader) return nullptr;
    GError* error = nullptr;
    if (!gdk_pixbuf_loader_write(loader, asset->data, asset->size, &error)) {
        if (error) g_error_free(error);
        g_object_unref(loader);
        return nullptr;
    }
    gdk_pixbuf_loader_close(loader, &error);
    if (error) g_error_free(error);
    GdkPixbuf* pix = gdk_pixbuf_loader_get_pixbuf(loader);
    if (pix) g_object_ref(pix);
    g_object_unref(loader);
    return pix;
}

static GdkPixbuf* loadPieceFile(const std::string& path) {
    if (!fileExists(path)) return nullptr;
    GError* err = nullptr;
    GdkPixbuf* pix = gdk_pixbuf_new_from_file(path.c_str(), &err);
    if (err) g_error_free(err);
    return pix;
}

static void freePieceImages() {
    for (auto& pix : app.pieceImages) {
        if (pix) {
            g_object_unref(G_OBJECT(pix));
            pix = nullptr;
        }
    }
    for (auto& pix : app.pieceImagesInverted) {
        if (pix) {
            g_object_unref(G_OBJECT(pix));
            pix = nullptr;
        }
    }
    app.pieceImagesLoaded = false;
}

static GdkPixbuf* makeInvertedPixbuf(GdkPixbuf* src) {
    if (!src) return nullptr;
    GdkPixbuf* dst = gdk_pixbuf_copy(src);
    if (!dst) return nullptr;
    int w = gdk_pixbuf_get_width(dst);
    int h = gdk_pixbuf_get_height(dst);
    int stride = gdk_pixbuf_get_rowstride(dst);
    int channels = gdk_pixbuf_get_n_channels(dst);
    guchar* pixels = gdk_pixbuf_get_pixels(dst);
    if (!pixels || channels < 3) return dst;
    for (int y = 0; y < h; ++y) {
        guchar* row = pixels + y * stride;
        for (int x = 0; x < w; ++x) {
            guchar* px = row + x * channels;
            px[0] = 255 - px[0];
            px[1] = 255 - px[1];
            px[2] = 255 - px[2];
        }
    }
    return dst;
}

static GdkPixbuf* tryLoadPieceImage(char p) {
    if (p == '.') return nullptr;
    std::vector<std::string> dirs{pieces_custom_dir(), pieces_default_dir()};
    std::vector<std::string> names{
        pieceShortName(p) + ".png",
        pieceLongName(p) + ".png"
    };
    for (const auto& dir : dirs) {
        for (const auto& name : names) {
            GdkPixbuf* pix = loadPieceFile(dir + "/" + name);
            if (pix) return pix;
        }
    }
    // Fall back to the artwork that is compiled into the binary. The
    // user-selected set wins; the remaining sets are generic fallbacks.
    std::vector<std::string> sets{pieceSetAssetName(app.pieceSet), "cburnett", "default", "custom"};
    for (const auto& set : sets) {
        for (const auto& name : names) {
            GdkPixbuf* pix = pixbufFromEmbeddedAsset("pieces/" + set + "/" + name);
            if (pix) return pix;
        }
    }
    return nullptr;
}

static void loadPieceImages() {
    freePieceImages();
    const char pieces[] = {'K','Q','R','B','N','P','k','q','r','b','n','p'};
    for (char p : pieces) {
        app.pieceImages[(unsigned char)p] = tryLoadPieceImage(p);
        if (app.pieceImages[(unsigned char)p]) {
            app.pieceImagesInverted[(unsigned char)p] = makeInvertedPixbuf(app.pieceImages[(unsigned char)p]);
        }
    }
    app.pieceImagesLoaded = true;
}

static bool drawPieceImage(cairo_t* cr, char p, double x, double y, double cell, bool upsideDown = false) {
    if (!app.pieceImagesLoaded) loadPieceImages();
    GdkPixbuf* pix = shouldInvertPieceImages() ? app.pieceImagesInverted[(unsigned char)p] : app.pieceImages[(unsigned char)p];
    if (!pix) pix = app.pieceImages[(unsigned char)p];
    if (!pix) return false;
    int pw = gdk_pixbuf_get_width(pix);
    int ph = gdk_pixbuf_get_height(pix);
    if (pw <= 0 || ph <= 0) return false;
    double target = cell * 0.86;
    double scale = target / std::max(pw, ph);
    double dx = x + (cell - pw * scale) / 2.0;
    double dy = y + (cell - ph * scale) / 2.0;
    cairo_save(cr);
    cairo_translate(cr, dx, dy);
    cairo_scale(cr, scale, scale);
    if (upsideDown) {
        // Pass-and-play: the side seated at the top of the screen reads its
        // pieces upside down, so their art is rotated 180 degrees.
        cairo_translate(cr, pw / 2.0, ph / 2.0);
        cairo_rotate(cr, M_PI);
        cairo_translate(cr, -pw / 2.0, -ph / 2.0);
    }
    gdk_cairo_set_source_pixbuf(cr, pix, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);
    return true;
}

static std::string pieceLetter(char p) {
    switch (piece_type(p)) {
        case 'k': return "K";
        case 'q': return "Q";
        case 'r': return "R";
        case 'b': return "B";
        case 'n': return "N";
        case 'p': return "P";
    }
    return "";
}

static void drawTextCentered(cairo_t* cr, const std::string& text, double x, double y, double w, double h, double size, bool bold=false) {
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);

    // Kindle users may intentionally run very large UI fonts.  Keep labels inside
    // their rectangles rather than letting text spill outside buttons/popups.
    double fitted = std::max(8.0, size);
    cairo_text_extents_t ext{};
    for (;;) {
        cairo_set_font_size(cr, fitted);
        cairo_text_extents(cr, text.c_str(), &ext);
        if ((ext.width <= std::max(4.0, w - 10.0) && ext.height <= std::max(4.0, h - 6.0)) || fitted <= 8.0) break;
        fitted -= 1.0;
    }

    double tx = x + (w - ext.width) / 2.0 - ext.x_bearing;
    double ty = y + (h - ext.height) / 2.0 - ext.y_bearing;
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, text.c_str());
}

static void drawTextLeft(cairo_t* cr, const std::string& text, double x, double y, double size, bool bold=false) {
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, text.c_str());
}

static std::vector<std::string> toolbarLabels() {
    return {"New", "Undo", "Resign", "Settings", "Exit"};
}

// Win/loss record shown at the right edge of the toolbar.
// Horizontal space the score text needs on the toolbar row (estimate, used
// both by the height calculator and the drawing code so they agree).
// One font size for every bar button (toolbar, hint strip) so the text looks
// uniform across the menu bar.
static double buttonFont() {
    return std::max(15.0, (double)app.uiFontSize - 4.0);
}

static std::map<std::string, int>& btnWidthCache() {
    static std::map<std::string, int> cache;
    return cache;
}

// Measures a label with the button font and returns a snug button width
// (text width plus fixed padding). The measurement is cached so the layout
// math can reuse it without a cairo context.
static int snugWidth(cairo_t* cr, const std::string& label) {
    double fs = buttonFont();
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, fs);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, label.c_str(), &ext);
    int w = (int)ext.x_advance + 30;
    btnWidthCache()[label] = w;
    return clampInt(w, 92, 300);
}

static int snugWidthCached(const std::string& label) {
    auto it = btnWidthCache().find(label);
    if (it != btnWidthCache().end()) return clampInt(it->second, 92, 300);
    return clampInt((int)(30 + label.size() * buttonFont() * 0.56), 92, 300);
}

// One shared height for every bar button (toolbar row and the hint button).
static int barButtonHeight() {
    return std::max(58, app.uiFontSize + 32);
}

static int toolbarScoreReserve(int W) {
    int sfs = std::max(16, app.uiFontSize - 10);
    int est = (int)(scoreText().size() * sfs * 0.52) + 10;
    return std::min(est, W / 3);
}

static int toolbarHeightFor(int W) {
    int margin = 8;
    int rowH = barButtonHeight() + 8;
    int rows = 1;
    int bx = margin;
    int maxX = W - margin - toolbarScoreReserve(W);
    for (const auto& label : toolbarLabels()) {
        int bw = snugWidthCached(tr(label));
        if (bx + bw > maxX && bx > margin) {
            rows++;
            bx = margin;
        }
        bx += bw + 6;
    }
    return margin + rows * rowH + margin;
}

struct Layout {
    int W = 0, H = 0;
    int margin = 8;
    int topH = 64;
    int statusH = 76;
    int tickerH = 0;
    int hintH = 0;
    int capturedH = 0;
    int board = 0, boardX = 0, boardY = 0, cell = 0;
};

static void startTrainingPicker();
static void startTrainingLevel(int level);
static void trainTryMove(int from, int to, char promo = 0);
static gboolean trainContinueDue(gpointer);
static void drawProfilePicker(cairo_t* cr, const Layout& L);
static void drawKeyboard(cairo_t* cr, const Layout& L);
static void drawTrainPicker(cairo_t* cr, const Layout& L);
static void drawTrainDone(cairo_t* cr, const Layout& L);
static bool handleKeyboardTap(int x, int y);
static bool handleProfilePickerTap(int x, int y);
static bool handleTrainTap(int x, int y);
static std::string trainTaskText();
static std::string trainLessonTitle();
static std::string exportPGN();
static void clearEvalState();
static void clearPendingMoveConfirm();

// The board spans the full window width (kochess style); below it sit the
// hint button (right) with the move ticker (left), then the captured pieces
// and the status text.
static Layout computeLayout(GtkWidget* widget) {
    GtkAllocation a;
    gtk_widget_get_allocation(widget, &a);
    Layout L;
    L.W = a.width; L.H = a.height;
    L.margin = 8;
    L.topH = toolbarHeightFor(L.W);
    L.statusH = std::max(104, app.uiFontSize * 2 + 36);
    L.tickerH = app.showMoveList ? std::max(34, app.uiFontSize + 10) : 0;
    // Generous tap target below the board, with breathing room from the board.
    // Strip below the board wraps the hint button (10px above, 8px below) and
    // leaves a tick of room for the ticker when it shares the row.
    L.hintH = std::max(L.tickerH, barButtonHeight() + 18);

    int capturedCell = std::max(28, std::min(52, app.uiFontSize + 10));
    L.capturedH = std::max(96, capturedCell * 2 + 40);

    int fixedH = L.topH + L.statusH + L.hintH + L.capturedH + L.margin;
    int availH = std::max(240, L.H - fixedH);
    int board = std::min(L.W, availH);
    board -= board % 8;
    L.board = std::max(240, board);
    L.cell = std::max(1, L.board / 8);
    L.boardX = (L.W - L.board) / 2;
    L.boardY = L.topH;
    return L;
}

// How hard the current engine level feels for a young beginner.
static std::string difficultyLabel() {
    int elo = currentEngineElo();
    if (elo <= 500) return tr("Easy");
    if (elo <= 1000) return tr("Medium");
    return tr("Hard");
}

static std::string moveSummaryLine() {
    const auto& moves = app.game.uciMoves();
    std::ostringstream os;
    os << tr("Move ") << (moves.size() / 2 + 1);
    os << "  " << engineModeLabel();
    if (app.engineMode != EngineMode::Off) os << "  Elo: " << currentEngineElo() << " (" << difficultyLabel() << ")";
    return os.str();
}

// ---------------------------------------------------------------------------
// Opening book detection (embedded ECO list, from the kochess KOReader plugin)
// ---------------------------------------------------------------------------

struct OpeningRecord {
    std::string eco;
    std::string name;
    std::string moves;  // space-separated SAN prefix, e.g. "e4 e5 Nf3"
};

static std::vector<OpeningRecord> g_openings;

static std::string jsonUnescape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char c = s[++i];
            switch (c) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    if (i + 4 < s.size()) {
                        std::string hex = s.substr(i + 1, 4);
                        long code = std::strtol(hex.c_str(), nullptr, 16);
                        if (code > 0 && code < 128) out += (char)code;
                        i += 4;
                    }
                    break;
                }
                default: out += c; break;
            }
        } else {
            out += s[i];
        }
    }
    return out;
}

// Reads the next JSON string literal starting the scan at data[pos].
static bool readJsonString(const std::string& text, unsigned int& pos, std::string& out) {
    unsigned int size = (unsigned int)text.size();
    while (pos < size && text[pos] != '"') {
        if (text[pos] == '\\' && pos + 1 < size) ++pos;
        ++pos;
    }
    if (pos >= size) return false;
    ++pos;
    std::string raw;
    while (pos < size) {
        char c = text[pos];
        if (c == '\\' && pos + 1 < size) { raw += c; raw += text[pos + 1]; pos += 2; continue; }
        if (c == '"') { ++pos; break; }
        raw += c;
        ++pos;
    }
    out = jsonUnescape(raw);
    return true;
}

// The opening list is a flat JSON array of {"eco","name","moves"} objects in
// a stable key order, so a tiny sequential scanner is enough (no JSON lib).
static void parseOpeningsJson(const std::string& text) {
    unsigned int pos = 0;
    for (;;) {
        size_t e = text.find("\"eco\"", pos);
        if (e == std::string::npos) break;
        pos = (unsigned int)(e + 5);
        OpeningRecord rec;
        if (!readJsonString(text, pos, rec.eco)) break;
        size_t n = text.find("\"name\"", pos);
        if (n == std::string::npos) break;
        pos = (unsigned int)(n + 6);
        if (!readJsonString(text, pos, rec.name)) break;
        size_t m = text.find("\"moves\"", pos);
        if (m == std::string::npos) break;
        pos = (unsigned int)(m + 7);
        if (!readJsonString(text, pos, rec.moves)) break;
        if (!rec.eco.empty() && !rec.moves.empty()) g_openings.push_back(rec);
    }
}

static void loadOpenings() {
    g_openings.clear();
    std::ifstream f((home_dir() + "/data/aperturas.json").c_str());
    if (f) {
        std::ostringstream os;
        os << f.rdbuf();
        parseOpeningsJson(os.str());
        if (!g_openings.empty()) return;
    }
    const EmbeddedAsset* asset = findEmbeddedAsset("data/aperturas.json");
    if (asset && asset->size > 0)
        parseOpeningsJson(std::string(reinterpret_cast<const char*>(asset->data), asset->size));
}

// Longest SAN prefix wins; the played line has its check/annotation marks
// stripped exactly like the kochess plugin does.
static std::string detectOpeningName() {
    if (g_openings.empty()) return "";
    std::string played;
    for (const auto& s : app.game.sanMoveList()) {
        std::string t;
        for (char c : s) if (c != '+' && c != '#' && c != '?' && c != '!') t += c;
        if (!t.empty()) {
            if (!played.empty()) played += ' ';
            played += t;
        }
    }
    if (played.empty()) return "";
    const OpeningRecord* best = nullptr;
    for (const auto& o : g_openings) {
        if (o.moves.size() > played.size()) continue;
        if (played.compare(0, o.moves.size(), o.moves) != 0) continue;
        if (!best || o.moves.size() > best->moves.size()) best = &o;
    }
    if (!best) return "";
    return best->name + " (" + best->eco + ")";
}

// ---------------------------------------------------------------------------
// Evaluation display (Stockfish info scores, normalized White-positive)
// ---------------------------------------------------------------------------

// Kid-friendly evaluation wording: plain statements instead of technical
// tags. The number stays in parentheses for anyone who wants it.
static void updateEvalText(bool whiteWasToMove) {
    const SearchEval& ev = app.engine.lastEval;
    if (!ev.valid) { app.evalText.clear(); return; }
    int sign = whiteWasToMove ? 1 : -1;
    char buf[96];
    if (ev.mate) {
        if (ev.value == 0) {
            std::snprintf(buf, sizeof(buf), "%s", tr("Checkmate!").c_str());
        } else {
            int m = ev.value * sign;
            int moves = (std::abs(ev.value) + 1) / 2;
            std::snprintf(buf, sizeof(buf), "%s %s %d %s",
                          tr(m > 0 ? "White" : "Black").c_str(),
                          tr("is about to checkmate.").c_str(), moves, tr("moves").c_str());
        }
    } else {
        double v = (ev.value * sign) / 100.0;
        double a = std::fabs(v);
        const char* key;
        if (a < 0.20) key = "About equal";
        else if (a < 0.50) key = v >= 0 ? "White is slightly stronger." : "Black is slightly stronger.";
        else if (a < 1.00) key = v >= 0 ? "White is stronger." : "Black is stronger.";
        else if (a < 2.00) key = v >= 0 ? "White is much stronger." : "Black is much stronger.";
        else if (a < 4.00) key = v >= 0 ? "White is winning." : "Black is winning.";
        else key = v >= 0 ? "White is winning easily." : "Black is winning easily.";
        if (a < 0.20) std::snprintf(buf, sizeof(buf), "%s", tr(key).c_str());
        else std::snprintf(buf, sizeof(buf), "%s (%+.2f)", tr(key).c_str(), v);
    }
    app.evalText = buf;
}

static void clearEvalState() {
    app.evalText.clear();
    app.engine.lastEval = SearchEval();
}

// Status middle line: opening name and/or the latest engine evaluation.
static std::string infoStatusLine() {
    std::string opening = detectOpeningName();
    const std::string& ev = app.evalText;
    if (opening.empty() && ev.empty()) return "";
    if (ev.empty()) return opening;
    if (opening.empty()) return ev;
    return opening + " | " + ev;
}

static void lastMoveSquares(int& from, int& to) {
    from = -1; to = -1;
    const auto& moves = app.game.uciMoves();
    if (moves.empty()) return;
    const std::string& u = moves.back();
    if (u.size() < 4) return;
    from = parse_square(u.substr(0, 2));
    to = parse_square(u.substr(2, 2));
}

static void drawButton(cairo_t* cr, const RectButton& b, double fontSize) {
    cairo_set_source_rgb(cr, 0.15, 0.15, 0.15);
    cairo_rectangle(cr, b.x, b.y, b.w, b.h);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    drawTextCentered(cr, b.label, b.x, b.y, b.w, b.h, fontSize, true);
}

static void drawToolbar(cairo_t* cr, int W) {
    app.buttons.clear();
    int margin = 8;
    int rowH = barButtonHeight() + 8;
    int maxX = W - margin - toolbarScoreReserve(W);
    int bx = margin;
    int by = margin;
    double fs = buttonFont();
    for (const auto& label : toolbarLabels()) {
        std::string text = tr(label);
        int bw = snugWidth(cr, text);
        if (bx + bw > maxX && bx > margin) {
            bx = margin;
            by += rowH;
        }
        RectButton b{text, bx, by, bw, rowH - 8, label};
        app.buttons.push_back(b);
        drawButton(cr, b, fs);
        bx += bw + 6;
    }
    // Win/loss record, right-aligned on the first toolbar row.
    std::string score = scoreText();
    int sfs = std::max(16, app.uiFontSize - 10);
    cairo_set_font_size(cr, sfs);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, score.c_str(), &ext);
    double sw = ext.x_advance + 4;
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    drawTextCentered(cr, score, W - margin - sw, margin, sw, rowH - 8, sfs, true);

}

static int capturedLabelWidth(int availableW = 0) {
    // Reserve a wider label area so captured-piece icons do not sit tight
    // against the text at large Kindle-friendly font sizes.
    int width = std::max(260, std::min(430, app.uiFontSize * 8));
    if (availableW > 0) width = std::min(width, std::max(110, availableW - 30));
    return width;
}

// Shrinks the font until the label fits the space that is available for it.
static int fittedLabelSize(cairo_t* cr, const std::string& label, int maxWidth, int desired) {
    int size = std::max(14, desired);
    while (size > 14) {
        cairo_set_font_size(cr, size);
        cairo_text_extents_t ext;
        cairo_text_extents(cr, label.c_str(), &ext);
        if (ext.x_advance <= (double)maxWidth) break;
        size--;
    }
    return size;
}

static void drawCapturedRow(cairo_t* cr, const std::string& label, const std::vector<char>& pieces, int x, int y, int w, int cell, int fs) {
    int labelW = capturedLabelWidth(w);
    int labelSize = fittedLabelSize(cr, label, labelW - 6, fs);
    drawTextLeft(cr, label, x, y + cell / 2.0 + fs * 0.4, labelSize, true);
    int px = x + labelW;
    int py = y;
    int maxX = x + w - cell - 4;
    for (char p : pieces) {
        if (px > maxX) break;
        if (!drawPieceImage(cr, p, px, py, cell)) {
            drawTextCentered(cr, pieceLetter(p), px, py, cell, cell, fs + 3, true);
        }
        px += cell + 3;
    }
    // Intentionally leave the row blank when nothing has been captured.
}

static void drawCapturedPieces(cairo_t* cr, const Layout& L) {
    auto caps = app.game.capturedPieces();
    if (caps.first.empty() && caps.second.empty()) return;
    int cell = std::max(28, std::min(52, app.uiFontSize + 10));
    int fs = std::max(18, std::min(32, app.uiFontSize - 4));
    int y0 = L.boardY + L.board + L.hintH + 6;
    drawCapturedRow(cr, "White", caps.first, L.boardX + 6, y0, L.board - 12, cell, fs);
    drawCapturedRow(cr, "Black", caps.second, L.boardX + 6, y0 + cell + 6, L.board - 12, cell, fs);
}

// Width of the hint button sitting at the right edge of the strip below the
// board (shared by the drawing code and the ticker, which leaves room for it).
static std::string hintButtonLabel() {
    int left = std::max(0, kHintsPerGame - app.game.hintsUsed);
    return tr("Hint") + " (" + std::to_string(left) + ")";
}

static int hintButtonWidth() {
    return clampInt(snugWidthCached(hintButtonLabel()) + 34, 190, 300);
}

// Strip right below the board: the hint button on the right (with a small gap
// below the board so it is easy to hit); the move ticker (when enabled)
// shares the space on the left.
static void drawHintStrip(cairo_t* cr, const Layout& L) {
    app.hintButtons.clear();
    int y = L.boardY + L.board + 10;
    int bh = barButtonHeight();
    if (app.trainMode) {
        std::string label = tr("Exit Training");
        int bw = clampInt(snugWidth(cr, label) + 34, 230, 360);
        int bx = L.boardX + L.board - bw;
        RectButton b{label, bx, y, bw, bh, "__trainexit"};
        app.hintButtons.push_back(b);
        drawButton(cr, b, buttonFont());
        // task progress on the left of the strip
        std::string prog = tr("Task") + " " + std::to_string(std::min((int)app.trainTasks.size(), (int)app.trainTaskIdx + 1))
                           + "/" + std::to_string(app.trainTasks.size());
        drawTextCentered(cr, prog, L.margin, y, L.board - bw - 3 * L.margin, bh, std::max(18, app.uiFontSize - 6), true);
        return;
    }
    std::string label = hintButtonLabel();
    int bw = clampInt(snugWidth(cr, label) + 34, 190, 300);
    int bx = L.boardX + L.board - bw;
    RectButton b{label, bx, y, bw, bh, "Hint"};
    app.hintButtons.push_back(b);
    drawButton(cr, b, buttonFont());
}

// One line of the latest SAN moves ("1. e4 e5  2. Nf3 Nc6"), truncated on the
// left so the most recent moves stay visible, like the kochess move log.
static std::string moveTickerLine(cairo_t* cr, int maxWidth, int fontSize) {
    const auto& sans = app.game.sanMoveList();
    if (sans.empty()) return "";
    std::vector<std::string> tokens;
    tokens.reserve(sans.size() * 2);
    char buf[32];
    for (size_t i = 0; i < sans.size(); ++i) {
        if (i % 2 == 0) {
            std::snprintf(buf, sizeof(buf), "%zu.", i / 2 + 1);
            tokens.push_back(buf);
        }
        tokens.push_back(sans[i]);
    }
    cairo_set_font_size(cr, fontSize);
    cairo_text_extents_t ext{};
    std::string line;
    size_t start = tokens.size();
    for (size_t i = tokens.size(); i-- > 0;) {
        std::string candidate = line.empty() ? tokens[i] : (tokens[i] + "  " + line);
        cairo_text_extents(cr, candidate.c_str(), &ext);
        if (ext.x_advance > (double)maxWidth && !line.empty()) { start = i + 1; break; }
        line = candidate;
        start = i;
    }
    // After left-truncation the ticker should start at a move boundary, so
    // drop leading half-moves until a move-number token ("N.") is first.
    while (start < tokens.size() && !line.empty() && tokens[start].back() != '.') {
        size_t p = line.find("  ");
        if (p == std::string::npos) { line.clear(); break; }
        line = line.substr(p + 2);
        ++start;
    }
    // Avoid ending up with a dangling move number after truncation.
    if (line.size() > 1 && line.back() == '.') line.clear();
    return line;
}

static void drawTicker(cairo_t* cr, const Layout& L) {
    if (L.tickerH <= 0) return;
    int y = L.boardY + L.board + 4;
    int regionW = L.board - hintButtonWidth() - 2 * L.margin;
    if (regionW < 120) return;
    // Thin separator between the board and the move ticker.
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.35);
    cairo_set_line_width(cr, 1.5);
    cairo_move_to(cr, L.margin + 4, y + 0.5);
    cairo_line_to(cr, L.margin + 4 + regionW, y + 0.5);
    cairo_stroke(cr);
    int fs = std::max(18, std::min(34, app.uiFontSize - 4));
    std::string line = moveTickerLine(cr, regionW, fs);
    if (line.empty()) return;
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    drawTextCentered(cr, line, L.margin, y + 3, regionW, L.hintH - 8, fs, false);
}

static void drawCoordinates(cairo_t* cr, const Layout& L) {
    if (!app.showCoordinates || L.cell < 34) return;
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    int fs = std::max(10, app.uiFontSize - 9);
    for (int vf = 0; vf < 8; ++vf) {
        int bf = app.flipped ? 7 - vf : vf;
        std::string file(1, (char)('a' + bf));
        drawTextCentered(cr, file, L.boardX + vf * L.cell, L.boardY + L.board - fs - 2, L.cell, fs + 2, fs, true);
    }
    for (int vr = 0; vr < 8; ++vr) {
        int br = app.flipped ? 7 - vr : vr;
        std::string rank(1, (char)('8' - br));
        drawTextCentered(cr, rank, L.boardX + 2, L.boardY + vr * L.cell + 1, fs + 4, fs + 6, fs, true);
    }
}

static void drawConfirmNew(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    double ow = std::min((double)L.W * 0.84, 620.0);
    double oh = 230;
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0,0,0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    drawTextCentered(cr, tr("Start a new game?"), ox, oy + 20, ow, 42, app.uiFontSize + 2, true);
    drawTextCentered(cr, tr("This will replace the current saved game."), ox + 20, oy + 76, ow - 40, 36, std::max(15, app.uiFontSize - 4), false);
    int bw = std::max(210, std::min(280, (int)(ow / 2 - 28)));
    int bh = std::max(60, std::min(76, app.uiFontSize + 24));
    RectButton cancel{tr("Cancel"), (int)(ox + ow/2 - bw - 12), (int)(oy + oh - bh - 24), bw, bh, "Cancel"};
    RectButton yes{tr("New"), (int)(ox + ow/2 + 12), (int)(oy + oh - bh - 24), bw, bh, "New"};
    app.overlayButtons.push_back(cancel); app.overlayButtons.push_back(yes);
    drawButton(cr, cancel, std::max(16, app.uiFontSize - 2));
    drawButton(cr, yes, std::max(16, app.uiFontSize - 2));
}

static void drawSettingsMain(cairo_t* cr, double ox, double oy, double ow) {
    bool locked = gameSetupLocked();
    int sfs = settingsFontSize();
    drawTextCentered(cr, tr("Settings"), ox, oy + 12, ow, std::max(56, sfs + 14), sfs + 6, true);
    drawTextCentered(cr, tr(locked ? "Engine side and Elo are locked after the first move." : "Set engine side and Elo before making the first move."),
                     ox + 22, oy + 70, ow - 44, std::max(38, sfs - 8), std::max(22, sfs - 18), false);

    int bw = (int)((ow - 96) / 2.0);
    int bh = std::max(66, std::min(88, sfs + 22));
    int left = (int)(ox + 42);
    int right = left + bw + 12;
    int y = (int)(oy + 118);
    int gap = bh + 10;

    std::string engineLabel = tr(locked ? "Engine Locked: " : "Engine: ");
    engineLabel += tr(app.engineMode == EngineMode::Off ? "Off" : (app.engineMode == EngineMode::Black ? "Black" : "White"));
    RectButton engine{engineLabel, left, y, bw * 2 + 12, bh, "Engine"}; y += gap;

    // Elo row: three buttons share the same width as one full-width row.
    int ew = (int)((ow - 96 - 24) / 3.0);
    RectButton eloDown{"Elo -250", left, y, ew, bh, "Elo -"};
    RectButton eloValue{"Elo: " + std::to_string(currentEngineElo()), left + ew + 12, y, ew, bh, "Elo"};
    RectButton eloUp{"Elo +250", left + (ew + 12) * 2, y, ew, bh, "Elo +"}; y += gap;

    RectButton restart{tr("Restart Engine"), left, y, bw, bh, "Restart Engine"};
    RectButton confirm{tr("Confirm Moves: ") + tr(app.confirmMoves ? "On" : "Off"), right, y, bw, bh, "Confirm Moves"}; y += gap;
    RectButton saves{tr("Save / Load"), left, y, bw, bh, "Save / Load"};
    RectButton history{tr("History"), right, y, bw, bh, "History"}; y += gap;
    RectButton review{tr("Review Game"), left, y, bw, bh, "Review Game"};
    RectButton train{tr("Training"), right, y, bw, bh, "Training"}; y += gap;

    RectButton player{tr("Player") + ": " + profileDisplayName(g_profile), left, y, bw, bh, "PlayerName"};
    RectButton coords{tr("Coordinates: ") + tr(app.showCoordinates ? "On" : "Off"), right, y, bw, bh, "Coordinates"}; y += gap;
    RectButton moves{tr("Move List: ") + tr(app.showMoveList ? "On" : "Off"), left, y, bw, bh, "Move List"};
    RectButton emptyBtn{"", left, y, bw, bh, "__none"}; y += gap;
    RectButton pieceSet{tr("Pieces: ") + pieceSetLabel(), left, y, bw, bh, "Pieces"};
    RectButton flip{tr("Flip: ") + flipModeLabel(), right, y, bw, bh, "Flip"}; y += gap;
    RectButton language{tr("Language") + ": " + languageLabel(), left, y, bw, bh, "Language"};
    RectButton resetScore{tr("Reset Score"), right, y, bw, bh, "Reset Score"}; y += gap;
    RectButton smaller{tr("Font -"), left, y, bw, bh, "Font -"};
    RectButton bigger{tr("Font +"), right, y, bw, bh, "Font +"}; y += gap;
    RectButton close{tr("Close Settings"), left, y, bw * 2 + 12, bh, "Close Settings"};

    app.overlayButtons = {engine, eloDown, eloValue, eloUp, restart, confirm, saves, history, review, train,
                          player, coords, moves, pieceSet, flip, language, resetScore, smaller, bigger, close};
    double fs = sfs;
    for (const auto& b : app.overlayButtons) drawButton(cr, b, fs);
}

static void drawSaveLoadSettings(cairo_t* cr, double ox, double oy, double ow, double oh) {
    int sfs = settingsFontSize();
    drawTextCentered(cr, tr("Save / Load Games"), ox, oy + 12, ow, std::max(56, sfs + 14), sfs + 4, true);
    drawTextCentered(cr, tr("Five local save slots. Loading replaces the current board."), ox + 20, oy + 72, ow - 40, std::max(38, sfs - 8), std::max(22, sfs - 18), false);

    int left = (int)(ox + 30);
    int y = (int)(oy + 126);
    int rowH = std::max(92, sfs + 48);
    int smallW = std::max(88, std::min(120, sfs * 2));
    int summaryW = (int)(ow - 70 - (smallW * 3 + 24));
    int bh = std::max(62, std::min(82, sfs + 20));
    app.overlayButtons.clear();
    double fs = std::max(24, std::min(48, sfs - 8));
    for (int i = 1; i <= 5; ++i) {
        drawTextLeft(cr, slotSummary(i), left, y + std::max(38, bh - 12), fs, false);
        RectButton save{tr("Save ") + std::to_string(i), left + summaryW, y, smallW, bh, "Save"};
        RectButton load{tr("Load ") + std::to_string(i), left + summaryW + smallW + 8, y, smallW, bh, "Load"};
        RectButton del{tr("Del ") + std::to_string(i), left + summaryW + (smallW + 8) * 2, y, smallW, bh, "Del"};
        app.overlayButtons.push_back(save); app.overlayButtons.push_back(load); app.overlayButtons.push_back(del);
        drawButton(cr, save, fs); drawButton(cr, load, fs); drawButton(cr, del, fs);
        y += rowH;
    }
    RectButton back{tr("Back"), left, (int)(oy + oh - 78), 190, 62, "Back"};
    RectButton close{tr("Close Settings"), left + 210, (int)(oy + oh - 78), 320, 62, "Close Settings"};
    app.overlayButtons.push_back(back); app.overlayButtons.push_back(close);
    drawButton(cr, back, fs);
    drawButton(cr, close, fs);
}

// Loads the archive listing for the history page (newest first).
static void enterHistoryPage() {
    app.historyFiles.clear();
    DIR* d = opendir(games_dir().c_str());
    if (d) {
        struct dirent* ent;
        while ((ent = readdir(d)) != nullptr) {
            std::string name = ent->d_name;
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".pgn") == 0)
                app.historyFiles.push_back(name);
        }
        closedir(d);
    }
    std::sort(app.historyFiles.begin(), app.historyFiles.end(), std::greater<std::string>());
    app.historyPage = 0;
}

static constexpr int kHistoryPerPage = 6;

static void drawHistorySettings(cairo_t* cr, double ox, double oy, double ow, double oh) {
    int sfs = settingsFontSize();
    drawTextCentered(cr, tr("History"), ox, oy + 12, ow, std::max(56, sfs + 14), sfs + 4, true);

    auto statLine = [&](const std::string& name, const int* v) {
        std::ostringstream os;
        os << tr(name) << " " << v[0] << "W-" << v[1] << "L-" << v[2] << "D";
        return os.str();
    };
    std::ostringstream stats;
    stats << statLine(tr("Easy"), app.statsE) << "  ·  " << statLine(tr("Medium"), app.statsM)
          << "  ·  " << statLine(tr("Hard"), app.statsH);
    drawTextCentered(cr, stats.str(), ox + 20, oy + 74, ow - 40, std::max(38, sfs - 8), std::max(20, sfs - 14), false);

    app.overlayButtons.clear();
    double fs = std::max(20, sfs - 12);
    // Keep the list above the navigation rows: the frame is only so tall.
    int navY = (int)(oy + oh - 152);
    int avail = navY - (int)(oy + 130) - 10;
    int rowH = std::max(52, std::min((int)barButtonHeight(), avail / kHistoryPerPage));
    int y = (int)(oy + 130);
    int base = app.historyPage * kHistoryPerPage;
    for (int i = 0; i < kHistoryPerPage; ++i) {
        int idx = base + i;
        if (idx >= (int)app.historyFiles.size()) break;
        std::string human;
        int plies = 0;
        std::string summary = pgnSummaryLine(games_dir() + "/" + app.historyFiles[idx], &human, &plies);
        RectButton b{summary, (int)(ox + 40), y, (int)(ow - 80), rowH - 8, "__pg" + std::to_string(i)};
        app.overlayButtons.push_back(b);
        drawButton(cr, b, fs);
        y += rowH;
    }
    if (app.historyFiles.empty())
        drawTextCentered(cr, tr("No saved games yet."), ox + 20, y + 10, ow - 40, 60, std::max(20, sfs - 14), false);

    // paging + navigation: two rows that stay inside the frame
    int pages = std::max(1, ((int)app.historyFiles.size() + kHistoryPerPage - 1) / kHistoryPerPage);
    int btnY = (int)(oy + oh - 80);
    int bw = (int)((ow - 96) / 4.0);
    RectButton prev{"\xE2\x97\x80", (int)(ox + 40), navY, bw, 62, "__hprev"};
    RectButton label2{std::to_string(app.historyPage + 1) + "/" + std::to_string(pages), (int)(ox + 40 + bw + 8), navY, bw, 62, "__none"};
    RectButton next{"\xE2\x96\xB6", (int)(ox + 40 + 2 * (bw + 8)), navY, bw, 62, "__hnext"};
    RectButton back{tr("Back"), (int)(ox + 40), btnY, bw, 62, "Back"};
    RectButton close{tr("Close Settings"), (int)(ox + 40 + bw + 8), btnY, ow - 60 - bw - 8, 62, "Close Settings"};
    RectButton all[] = {prev, label2, next, back, close};
    for (auto& b : all) { if (b.key != "__none") app.overlayButtons.push_back(b); }
    drawButton(cr, prev, fs);
    drawTextCentered(cr, label2.label, label2.x, label2.y, label2.w, label2.h, fs, true);
    drawButton(cr, next, fs);
    drawButton(cr, back, fs);
    drawButton(cr, close, fs);
}

static void drawSettings(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    double ow = std::min((double)L.W * 0.96, 1040.0);
    double oh = std::min((double)L.H * 0.94, 1140.0);
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0,0,0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);

    if (app.settingsPage == 1) drawSaveLoadSettings(cr, ox, oy, ow, oh);
    else if (app.settingsPage == 2) drawHistorySettings(cr, ox, oy, ow, oh);
    else drawSettingsMain(cr, ox, oy, ow);
}

static void drawMoveConfirm(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    double ow = std::min((double)L.W * 0.84, 620.0);
    double oh = 230;
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0,0,0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    std::string text = tr("Confirm move ") + square_name(app.confirmFrom) + "-" + square_name(app.confirmTo);
    if (app.confirmPromotion) {
        text += "=";
        text.push_back((char)std::toupper((unsigned char)app.confirmPromotion));
    }
    text += "?";
    drawTextCentered(cr, text, ox + 20, oy + 24, ow - 40, 60, std::min(34, app.uiFontSize + 3), true);
    int bw = 190, bh = 56;
    RectButton cancel{tr("Cancel"), (int)(ox + ow/2 - bw - 12), (int)(oy + oh - bh - 28), bw, bh, "Cancel"};
    RectButton yes{tr("Confirm"), (int)(ox + ow/2 + 12), (int)(oy + oh - bh - 28), bw, bh, "Confirm"};
    app.overlayButtons.push_back(cancel); app.overlayButtons.push_back(yes);
    drawButton(cr, cancel, std::max(16, std::min(24, app.uiFontSize - 2)));
    drawButton(cr, yes, std::max(16, std::min(24, app.uiFontSize - 2)));
}

static void drawReviewControls(cairo_t* cr, const Layout& L) {
    if (!app.reviewMode) { app.reviewButtons.clear(); return; }
    app.reviewButtons.clear();
    int total = (int)app.game.uciMoves().size();
    int w = std::min(L.W - 40, 680);
    int h = 92;
    int x = (L.W - w) / 2;
    int y = L.H - L.statusH - h - 8;
    if (y < L.boardY + L.board - h) y = L.boardY + L.board - h - 10;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0,0,0);
    cairo_set_line_width(cr, 3.0);
    cairo_stroke(cr);
    drawTextCentered(cr, tr("Review mode. ") + std::to_string(app.reviewPly) + tr(" / ") + std::to_string(total) + tr(" plies"), x, y + 4, w, 30, std::max(13, std::min(22, app.uiFontSize - 5)), true);
    int bw = (w - 48) / 3;
    RectButton prev{tr("Prev"), x + 12, y + 42, bw, 40, "Prev"};
    RectButton next{tr("Next"), x + 24 + bw, y + 42, bw, 40, "Next"};
    RectButton exit{tr("Exit Review"), x + 36 + bw * 2, y + 42, bw, 40, "Exit Review"};
    app.reviewButtons.push_back(prev); app.reviewButtons.push_back(next); app.reviewButtons.push_back(exit);
    drawButton(cr, prev, std::max(13, std::min(20, app.uiFontSize - 6)));
    drawButton(cr, next, std::max(13, std::min(20, app.uiFontSize - 6)));
    drawButton(cr, exit, std::max(13, std::min(20, app.uiFontSize - 6)));
}

static void drawGameOver(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    double ow = std::min((double)L.W * 0.84, 650.0);
    std::string score = scoreLine();
    double oh = score.empty() ? 250 : 300;
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0,0,0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    drawTextCentered(cr, app.gameOverText.empty() ? tr("Game Over") : app.gameOverText, ox + 20, oy + 24, ow - 40, 76, app.uiFontSize + 5, true);
    if (!score.empty())
        drawTextCentered(cr, score, ox + 20, oy + 108, ow - 40, 46, std::max(20, app.uiFontSize - 8), false);
    int bw = std::max(230, std::min(320, (int)(ow - 80)));
    int bh = std::max(62, std::min(78, app.uiFontSize + 24));
    RectButton yes{tr("New"), (int)(ox + ow/2 - bw/2), (int)(oy + oh - bh - 24), bw, bh, "New"};
    app.overlayButtons.push_back(yes);
    drawButton(cr, yes, std::max(17, app.uiFontSize - 1));
}

static void drawConfirmResign(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    double ow = std::min((double)L.W * 0.84, 620.0);
    double oh = 230;
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0,0,0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    drawTextCentered(cr, tr("Resign the game?"), ox, oy + 20, ow, 42, app.uiFontSize + 2, true);
    drawTextCentered(cr, trSide(app.game.whiteToMove()) + tr(" resigns and loses."),
                     ox + 20, oy + 76, ow - 40, 36, std::max(15, app.uiFontSize - 4), false);
    int bw = std::max(210, std::min(280, (int)(ow / 2 - 28)));
    int bh = std::max(60, std::min(76, app.uiFontSize + 24));
    RectButton cancel{tr("Cancel"), (int)(ox + ow/2 - bw - 12), (int)(oy + oh - bh - 24), bw, bh, "Cancel"};
    RectButton yes{tr("Resign"), (int)(ox + ow/2 + 12), (int)(oy + oh - bh - 24), bw, bh, "Resign"};
    app.overlayButtons.push_back(cancel); app.overlayButtons.push_back(yes);
    drawButton(cr, cancel, std::max(16, app.uiFontSize - 2));
    drawButton(cr, yes, std::max(16, app.uiFontSize - 2));
}

// Contrast-aware marker color: dark ink on light squares, light ink on dark
// ones, so highlights stay visible everywhere on the grayscale board.
static void setContrastColor(cairo_t* cr, bool lightSquare) {
    if (lightSquare) cairo_set_source_rgb(cr, 0.05, 0.05, 0.05);
    else cairo_set_source_rgb(cr, 0.97, 0.97, 0.97);
}

// Four L-shaped corner marks inside a square (last-move destination).
static void drawCornerBrackets(cairo_t* cr, double x, double y, double cell, bool lightSquare) {
    double inset = cell * 0.07;
    double arm = cell * 0.28;
    double t = std::max(3.0, cell * 0.055);
    setContrastColor(cr, lightSquare);
    cairo_set_line_width(cr, t);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    double x2 = x + cell, y2 = y + cell;
    cairo_move_to(cr, x + inset, y + inset + arm);           cairo_line_to(cr, x + inset, y + inset);           cairo_line_to(cr, x + inset + arm, y + inset);
    cairo_move_to(cr, x2 - inset - arm, y + inset);          cairo_line_to(cr, x2 - inset, y + inset);          cairo_line_to(cr, x2 - inset, y + inset + arm);
    cairo_move_to(cr, x2 - inset, y2 - inset - arm);         cairo_line_to(cr, x2 - inset, y2 - inset);         cairo_line_to(cr, x2 - inset - arm, y2 - inset);
    cairo_move_to(cr, x + inset + arm, y2 - inset);          cairo_line_to(cr, x + inset, y2 - inset);          cairo_line_to(cr, x + inset, y2 - inset - arm);
    cairo_stroke(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
    cairo_set_line_width(cr, 1.0);
}

// Small filled dot in the top-left corner of a square (last-move origin).
static void drawCornerDot(cairo_t* cr, double x, double y, double cell, bool lightSquare) {
    double r = std::max(4.0, cell * 0.09);
    setContrastColor(cr, lightSquare);
    cairo_arc(cr, x + cell * 0.14, y + cell * 0.14, r, 0, 6.28318);
    cairo_fill(cr);
}

static gboolean on_draw(GtkWidget* widget, GdkEventExpose*, gpointer) {
    cairo_t* cr = gdk_cairo_create(widget->window);
    Layout L = computeLayout(widget);
    int W = L.W, H = L.H;

    cairo_set_source_rgb(cr, 0.92, 0.92, 0.90);
    cairo_paint(cr);

    drawToolbar(cr, W);

    Position displayPos = app.reviewMode ? app.game.positionAfterPly(app.reviewPly) : app.game.state();

    std::vector<Move> selectedMoves;
    if (!app.reviewMode && app.selected >= 0) selectedMoves = app.game.legalMovesFrom(app.selected);

    int checkSq = app.reviewMode ? -1 : app.game.checkSquare();

    int lastFrom = -1, lastTo = -1;
    if (app.reviewMode) {
        const auto& moves = app.game.uciMoves();
        if (app.reviewPly > 0 && app.reviewPly <= (int)moves.size()) {
            const std::string& u = moves[app.reviewPly - 1];
            if (u.size() >= 4) { lastFrom = parse_square(u.substr(0,2)); lastTo = parse_square(u.substr(2,2)); }
        }
    } else {
        lastMoveSquares(lastFrom, lastTo);
    }

    for (int vr = 0; vr < 8; ++vr) {
        for (int vf = 0; vf < 8; ++vf) {
            int br = app.flipped ? 7 - vr : vr;
            int bf = app.flipped ? 7 - vf : vf;
            int s = sq(br, bf);
            bool light = ((br + bf) % 2 == 0);
            double px = L.boardX + vf * L.cell;
            double py = L.boardY + vr * L.cell;
            // High-contrast neutral grays (as used by kochess) read best on E Ink.
            if (light) cairo_set_source_rgb(cr, 0.72, 0.72, 0.72);
            else cairo_set_source_rgb(cr, 0.30, 0.30, 0.30);
            cairo_rectangle(cr, px, py, L.cell, L.cell);
            cairo_fill(cr);

            // Last move: corner brackets on the destination square and a small
            // dot on the origin square (contrast-aware, visible on both tones).
            if (s == lastTo) drawCornerBrackets(cr, px, py, L.cell, light);
            else if (s == lastFrom) drawCornerDot(cr, px, py, L.cell, light);

            if (s == checkSq) {
                // King in check: SOLID inverted square plus a heavy contrast
                // frame — alpha washes lose contrast on E Ink after refresh,
                // a solid tone always reads.
                if (light) cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
                else cairo_set_source_rgb(cr, 0.88, 0.88, 0.88);
                cairo_rectangle(cr, px + 1, py + 1, L.cell - 2, L.cell - 2);
                cairo_fill_preserve(cr);
                setContrastColor(cr, light);
                cairo_set_line_width(cr, 6.0);
                cairo_stroke(cr);
                cairo_set_line_width(cr, 1.0);
            }

            if (!app.reviewMode && (s == app.hintFrom || s == app.hintTo)) {
                cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.42);
                cairo_rectangle(cr, px + 8, py + 8, L.cell - 16, L.cell - 16);
                cairo_fill(cr);
                setContrastColor(cr, light);
                cairo_set_line_width(cr, 4.0);
                cairo_rectangle(cr, px + 8, py + 8, L.cell - 16, L.cell - 16);
                cairo_stroke(cr);
                cairo_set_line_width(cr, 1.0);
            }

            if (!app.reviewMode && s == app.selected) {
                setContrastColor(cr, light);
                cairo_set_line_width(cr, 4.0);
                cairo_rectangle(cr, px + 3, py + 3, L.cell - 6, L.cell - 6);
                cairo_stroke(cr);
                cairo_set_line_width(cr, 1.0);
            }

            bool isTarget = false;
            for (const auto& m : selectedMoves) if (m.to == s) { isTarget = true; break; }
            if (isTarget) {
                // Move targets are always inked in black for a uniform look.
                cairo_set_source_rgb(cr, 0.05, 0.05, 0.05);
                if (displayPos.b[s] == '.') {
                    cairo_arc(cr, px + L.cell / 2.0, py + L.cell / 2.0, L.cell * 0.12, 0, 6.28318);
                    cairo_fill(cr);
                } else {
                    cairo_set_line_width(cr, 5.0);
                    cairo_rectangle(cr, px + 5, py + 5, L.cell - 10, L.cell - 10);
                    cairo_stroke(cr);
                    cairo_set_line_width(cr, 1.0);
                }
            }

            char p = displayPos.b[s];
            if (p != '.') {
                bool upsideDown = false;
                if (app.engineMode == EngineMode::Off) {
                    // Pass-and-play: the side drawn at the top of the screen
                    // gets rotated art so both players read their pieces
                    // upright with the device standing between them.
                    bool topIsWhite = app.flipped;
                    if (topIsWhite == is_white_piece(p)) upsideDown = true;
                }
                if (!drawPieceImage(cr, p, px, py, L.cell, upsideDown)) {
                    double cx = L.boardX + vf * L.cell + L.cell / 2.0;
                    double cy = L.boardY + vr * L.cell + L.cell / 2.0;
                    double rad = L.cell * 0.36;
                    bool drawAsWhite = is_white_piece(p);
                    if (shouldInvertPieceImages()) drawAsWhite = !drawAsWhite;
                    if (drawAsWhite) {
                        cairo_set_source_rgb(cr, 0.96, 0.96, 0.92);
                        cairo_arc(cr, cx, cy, rad, 0, 6.28318);
                        cairo_fill_preserve(cr);
                        cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
                        cairo_set_line_width(cr, 2.0);
                        cairo_stroke(cr);
                        cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
                    } else {
                        cairo_set_source_rgb(cr, 0.03, 0.03, 0.03);
                        cairo_arc(cr, cx, cy, rad, 0, 6.28318);
                        cairo_fill(cr);
                        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
                    }
                    drawTextCentered(cr, pieceLetter(p), L.boardX + vf * L.cell, L.boardY + vr * L.cell + 2, L.cell, L.cell, L.cell * 0.46, true);
                }
            }
        }
    }

    // Training aid: after a wrong try the square the exercise asks for is
    // circled and the piece that has to move is dotted.
    if (app.trainMode && !app.reviewMode &&
        app.trainWrongTries > 0 && app.trainTaskIdx < app.trainTasks.size()) {
        const TrainingTask& t = app.trainTasks[app.trainTaskIdx];
        auto squarePixel = [&](int s, double& px, double& py) {
            int r = row_of(s), f = file_of(s);
            int vr = app.flipped ? 7 - r : r;
            int vf = app.flipped ? 7 - f : f;
            px = L.boardX + vf * L.cell;
            py = L.boardY + vr * L.cell;
        };
        int target = -1, source = -1;
        if (t.type == "sequence" && app.trainStepIdx < t.steps.size()) {
            const std::string& mv = t.steps[app.trainStepIdx].move;
            if (mv.size() >= 4) {
                source = parse_square(mv.substr(0, 2));
                target = parse_square(mv.substr(2, 2));
            }
        }
        if (target >= 0) {
            double px, py;
            squarePixel(target, px, py);
            bool light = ((row_of(target) + file_of(target)) % 2 == 0);
            setContrastColor(cr, light);
            cairo_set_line_width(cr, 5.0);
            cairo_arc(cr, px + L.cell / 2.0, py + L.cell / 2.0, L.cell * 0.34, 0, 6.28318);
            cairo_stroke(cr);
            cairo_set_line_width(cr, 1.0);
        }
        // The piece to pick up.
        int src = source;
        if (src >= 0) {
            double px, py;
            squarePixel(src, px, py);
            bool light = ((row_of(src) + file_of(src)) % 2 == 0);
            setContrastColor(cr, light);
            cairo_set_line_width(cr, 4.0);
            cairo_arc(cr, px + L.cell * 0.18, py + L.cell * 0.82, L.cell * 0.09, 0, 6.28318);
            cairo_stroke(cr);
            cairo_set_line_width(cr, 1.0);
        }
    }

    drawCoordinates(cr, L);

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 2.0);
    cairo_rectangle(cr, L.boardX, L.boardY, L.board, L.board);
    cairo_stroke(cr);

    drawHintStrip(cr, L);
    drawTicker(cr, L);
    drawCapturedPieces(cr, L);

    std::string status = app.reviewMode ? (tr("Review mode. ") + std::to_string(app.reviewPly) + tr(" / ") + std::to_string((int)app.game.uciMoves().size()) + tr(" plies")) : (app.uiStatus.empty() ? app.game.status() : app.uiStatus);
    if (!app.reviewMode && app.uiStatus.empty() && !hintMoveText().empty()) status = hintMoveText();
    std::string info = infoStatusLine();
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    if (app.trainMode) {
        // Training: the exercise text is the main status line; the feedback
        // of the last try ("Correct!" / "Not quite") is shown underneath so
        // the child always sees whether the move was accepted.
        drawTextCentered(cr, trainTaskText(), L.margin, H - L.statusH + 2, W - 2 * L.margin, L.statusH * 0.44, app.uiFontSize - 2, true);
        std::string fb = app.uiStatus;
        if (!fb.empty()) {
            bool good = (fb == tr("Correct!"));
            cairo_set_source_rgb(cr, good ? 0.0 : 0.45, good ? 0.0 : 0.45, good ? 0.0 : 0.45);
            drawTextCentered(cr, fb, L.margin, H - L.statusH + L.statusH * 0.46, W - 2 * L.margin, L.statusH * 0.26, std::max(17, app.uiFontSize - 4), true);
        }
        std::string nm = trainLessonTitle();
        drawTextCentered(cr, nm, L.margin, H - L.statusH + L.statusH * 0.74, W - 2 * L.margin, L.statusH * 0.24, std::max(14, app.uiFontSize - 10), false);
    } else {
        drawTextCentered(cr, status, L.margin, H - L.statusH + 2, W - 2 * L.margin, L.statusH * 0.42, app.uiFontSize + 2, true);
        if (!info.empty())
            drawTextCentered(cr, info, L.margin, H - L.statusH + L.statusH * 0.44, W - 2 * L.margin, L.statusH * 0.24, std::max(14, app.uiFontSize - 12), false);
        drawTextCentered(cr, moveSummaryLine(), L.margin, H - L.statusH + (info.empty() ? L.statusH * 0.58 : L.statusH * 0.70), W - 2 * L.margin, L.statusH * 0.32, std::max(17, app.uiFontSize - 4), false);
    }

    if (app.pendingFrom >= 0) {
        double ox = L.boardX + L.board * 0.1;
        double oy = L.boardY + L.board * 0.34;
        double ow = L.board * 0.8;
        double oh = std::max(230.0, L.board * 0.34);
        cairo_set_source_rgb(cr, 0.92, 0.92, 0.90);
        cairo_rectangle(cr, ox, oy, ow, oh);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
        cairo_set_line_width(cr, 3.0);
        cairo_stroke(cr);
        drawTextCentered(cr, tr("Promote to"), ox, oy + 10, ow, 46, app.uiFontSize, true);

        const char promos[4] = {'q', 'r', 'b', 'n'};
        const char* labels[4] = {"Q", "R", "B", "N"};
        char sourcePawn = '.';
        if (app.pendingFrom >= 0 && app.pendingFrom < 64) sourcePawn = app.game.state().b[app.pendingFrom];
        bool promoteWhite = is_white_piece(sourcePawn);

        for (int i = 0; i < 4; ++i) {
            double x = ox + 18 + i * (ow - 36) / 4.0;
            double y = oy + 68;
            double w = (ow - 52) / 4.0;
            double h = oh - 88;
            cairo_set_source_rgb(cr, 0.96, 0.96, 0.94);
            cairo_rectangle(cr, x, y, w, h);
            cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
            cairo_stroke(cr);

            char displayPiece = promoteWhite ? (char)std::toupper((unsigned char)promos[i]) : promos[i];
            double pieceSize = std::min(w, h) * 0.86;
            double px = x + (w - pieceSize) / 2.0;
            double py = y + (h - pieceSize) / 2.0;
            if (!drawPieceImage(cr, displayPiece, px, py, pieceSize)) {
                drawTextCentered(cr, labels[i], x, y, w, h, std::max(30, app.uiFontSize + 8), true);
            }
        }
    }

    drawReviewControls(cr, L);

    if (app.showGameOver) drawGameOver(cr, L);
    else if (app.confirmResign) drawConfirmResign(cr, L);
    else if (app.confirmNew) drawConfirmNew(cr, L);
    else if (app.showMoveConfirm) drawMoveConfirm(cr, L);
    else if (app.showSettings) drawSettings(cr, L);
    if (app.showProfilePicker) drawProfilePicker(cr, L);
    if (app.showKeyboard) drawKeyboard(cr, L);
    if (app.showTrainPicker) drawTrainPicker(cr, L);
    if (app.showTrainDone) drawTrainDone(cr, L);

    cairo_destroy(cr);
    return FALSE;
}

static void flush_gui() {
    if (app.area) gtk_widget_queue_draw(app.area);
    while (gtk_events_pending()) gtk_main_iteration();
}

static void maybeEngineMove() {
    if (!engineShouldMove()) return;
    auto legal = app.game.legalMoves();
    if (legal.empty()) return;
    int elo = currentEngineElo();
    int mt = engineMovetimeForElo(elo);
    app.uiStatus = tr("Engine thinking at Elo ") + std::to_string(elo) + tr("...");
    flush_gui();
    bool whiteWasToMove = app.game.whiteToMove();
    std::string err;
    std::string mv = app.engine.bestMove(engine_path(), app.game.uciMoves(), mt, elo, err);
    updateEvalText(whiteWasToMove);
    app.uiStatus.clear();
    // Kid-friendly weakening: at low ratings the engine sometimes plays a
    // random legal move instead of its best one (blunder map). The hint
    // feature bypasses this entirely.
    if (!mv.empty()) {
        int blunderPercent = 0;
        if (elo <= 250) blunderPercent = 50;
        else if (elo <= 500) blunderPercent = 35;
        else if (elo <= 750) blunderPercent = 20;
        if (blunderPercent > 0 && !legal.empty()) {
            static std::mt19937 rng((unsigned)std::time(nullptr));
            std::uniform_int_distribution<int> pct(1, 100);
            if (pct(rng) <= blunderPercent) {
                std::uniform_int_distribution<size_t> pick(0, legal.size() - 1);
                const Move& m = legal[pick(rng)];
                mv = square_name(m.from) + square_name(m.to);
                if (m.promotion) mv += m.promotion;
                app.uiStatus = tr("Blunder mode.");
            }
        }
    }
    if (mv.empty()) {
        app.uiStatus = err.empty() ? tr("Engine produced no move.") : err;
    } else if (!app.game.makeUciMove(mv)) {
        app.uiStatus = tr("Engine sent illegal move: ") + mv;
    } else {
        app.game.save();
        updateGameOverPopup();
    }
    if (app.area) gtk_widget_queue_draw(app.area);
}

// State snapshot taken when an engine turn is scheduled; the callback drops
// the schedule if the game moved on meanwhile (undo, new game, resign...).
static size_t engineWaitMoves = 0;
static bool engineWaitWhite = true;

static gboolean engineTurnDue(gpointer) {
    if (app.game.uciMoves().size() != engineWaitMoves ||
        app.game.whiteToMove() != engineWaitWhite ||
        app.reviewMode || app.resigned || app.showGameOver || app.trainMode) {
        return FALSE;
    }
    maybeEngineMove();
    return FALSE;
}

// Gives the player a moment to take in their own move before the engine
// replies. The wait is non-blocking (taps still work) and the status shows
// that the engine is thinking.
static void scheduleEngineTurn() {
    if (!engineShouldMove()) return;
    engineWaitMoves = app.game.uciMoves().size();
    engineWaitWhite = app.game.whiteToMove();
    app.uiStatus = tr("Engine thinking at Elo ") + std::to_string(currentEngineElo()) + tr("...");
    if (app.area) gtk_widget_queue_draw(app.area);
    g_timeout_add(1000, engineTurnDue, nullptr);
}

static int boardSquareFromXY(GtkWidget* widget, int x, int y) {
    Layout L = computeLayout(widget);
    if (x < L.boardX || x >= L.boardX + L.board || y < L.boardY || y >= L.boardY + L.board) return -1;
    int vf = (x - L.boardX) / L.cell;
    int vr = (y - L.boardY) / L.cell;
    int br = app.flipped ? 7 - vr : vr;
    int bf = app.flipped ? 7 - vf : vf;
    return sq(br, bf);
}

static void clearPendingMoveConfirm() {
    app.showMoveConfirm = false;
    app.confirmFrom = app.confirmTo = -1;
    app.confirmPromotion = 0;
}

static void beginMoveConfirm(int from, int to, char promo = 0) {
    app.confirmFrom = from;
    app.confirmTo = to;
    app.confirmPromotion = promo;
    app.showMoveConfirm = true;
    app.selected = -1;
    app.pendingFrom = app.pendingTo = -1;
}

static void commitHumanMove(int from, int to, char promo = 0) {
    // Promotion used a separate pendingFrom/pendingTo overlay.  If these are
    // not cleared before committing the selected promotion, the promotion
    // popup can remain active after the move and trap all subsequent taps.
    // (This must happen before the training branch below as well.)
    app.pendingFrom = -1;
    app.pendingTo = -1;
    if (app.trainMode) {
        // Training: the move is checked against the exercise instead of being
        // played as a real game move (and the engine must not reply).
        trainTryMove(from, to, promo);
        return;
    }
    app.resigned = false;
    app.resignedMessage.clear();
    app.showGameOver = false;
    app.gameOverText.clear();
    app.hintFrom = app.hintTo = -1;
    clearPendingMoveConfirm();

    if (app.game.makeMove(from, to, promo)) {
        app.game.save();
        app.selected = -1;
        gtk_widget_queue_draw(app.area);
        if (!updateGameOverPopup()) scheduleEngineTurn();
    }
}

static void requestHint() {
    if (app.reviewMode) { app.uiStatus = tr("Exit review mode before requesting a hint."); return; }
    if (app.game.legalMoves().empty()) { app.uiStatus = tr("No legal moves available."); return; }
    if (app.game.hintsUsed >= kHintsPerGame) {
        app.uiStatus = tr("Hint limit reached (7 per game).");
        if (app.area) gtk_widget_queue_draw(app.area);
        return;
    }
    int elo = currentEngineElo();
    app.uiStatus = tr("Stockfish calculating hint...");
    flush_gui();
    bool whiteWasToMove = app.game.whiteToMove();
    std::string err;
    std::string mv = app.engine.bestMove(engine_path(), app.game.uciMoves(), std::max(750, engineMovetimeForElo(elo)), elo, err);
    updateEvalText(whiteWasToMove);
    if (mv.size() >= 4) {
        app.hintFrom = parse_square(mv.substr(0,2));
        app.hintTo = parse_square(mv.substr(2,2));
        app.game.hintsUsed++;
        app.game.save();
        app.uiStatus = tr("Hint: ") + mv.substr(0,2) + "-" + mv.substr(2,2) +
                       "  (" + tr("left") + " " + std::to_string(kHintsPerGame - app.game.hintsUsed) + ")";
    } else {
        app.hintFrom = app.hintTo = -1;
        app.uiStatus = err.empty() ? tr("No hint available.") : err;
    }
    if (app.area) gtk_widget_queue_draw(app.area);
}

// ---------------------------------------------------------------------------
// Player profiles
// ---------------------------------------------------------------------------

// Switches to another profile: saves the current state first, then loads the
// other profile's settings, game and score.
static void switchProfile(const std::string& name) {
    if (name.empty() || name == g_profile) return;
    app.game.save();
    saveAppSettings();
    g_profile = name;
    saveGlobalConfig();
    mkdirs(data_root());
    mkdirs(slots_dir());
    mkdirs(games_dir());
    freePieceImages();
    loadAppSettings();
    applyBoardOrientation();
    loadPieceImages();
    clearEvalState();
    app.game = ChessGame();
    bool resumed = app.game.load();
    app.game.retranslateStatus(resumed);
    app.selected = -1;
    app.pendingFrom = app.pendingTo = -1;
    clearPendingMoveConfirm();
    app.hintFrom = app.hintTo = -1;
    app.reviewMode = false;
    app.reviewPly = 0;
    app.resigned = false;
    app.resignedMessage.clear();
    app.confirmResign = false;
    app.confirmNew = false;
    app.showGameOver = false;
    app.gameOverText.clear();
    app.uiStatus = tr("Player") + ": " + profileDisplayName(name);
    updateGameOverPopup();
    scheduleEngineTurn();
    if (app.area) gtk_widget_queue_draw(app.area);
}

// Per-profile win/loss record for the picker rows ("1W 0L 2D").
static std::string profileScoreLine(const std::string& name) {
    int w = 0, l = 0, d = 0;
    std::ifstream f((profiles_dir() + "/" + name + "/data/settings.txt").c_str());
    if (name == "player1") f.close(), f.clear(), f.open((home_dir() + "/data/settings.txt").c_str());
    std::string line;
    if (f) {
        while (std::getline(f, line)) {
            if (line.rfind("score_w=", 0) == 0) w = std::max(0, std::atoi(line.c_str() + 8));
            else if (line.rfind("score_l=", 0) == 0) l = std::max(0, std::atoi(line.c_str() + 8));
            else if (line.rfind("score_d=", 0) == 0) d = std::max(0, std::atoi(line.c_str() + 8));
        }
    }
    if (w + l + d == 0) return "";
    std::ostringstream os;
    os << "  " << w << "W " << l << "L " << d << "D";
    return os.str();
}

static void drawProfilePicker(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    double ow = std::min((double)L.W * 0.9, 900.0);
    double oh = std::min((double)L.H * 0.9, 1000.0);
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    drawTextCentered(cr, tr("Players"), ox, oy + 12, ow, std::max(56, settingsFontSize() + 14), settingsFontSize() + 6, true);

    auto list = loadProfileList();
    int y = (int)(oy + 110);
    int bh = std::max(72, barButtonHeight() + 6);
    double fs = std::max(20, settingsFontSize() - 10);
    for (const auto& name : list) {
        std::string label = (name == g_profile ? "\xE2\x80\xA2 " : "") + profileDisplayName(name) + profileScoreLine(name);
        RectButton b{label, (int)(ox + 40), y, (int)(ow - 80), bh, name};
        app.overlayButtons.push_back(b);
        drawButton(cr, b, fs);
        y += bh + 10;
        if (y + bh > oy + oh - 190) break;
    }

    int bw = (int)((ow - 96) / 2.0);
    int bh2 = std::max(62, barButtonHeight());
    int by = (int)(oy + oh - bh2 - 28);
    RectButton add{tr("Add"), (int)(ox + 42), by, bw, bh2, "__add"};
    RectButton close{tr("Close Settings"), (int)(ox + 42 + bw + 12), by, bw, bh2, "__close"};
    app.overlayButtons.push_back(add);
    app.overlayButtons.push_back(close);
    drawButton(cr, add, std::max(16, app.uiFontSize - 2));
    drawButton(cr, close, std::max(16, app.uiFontSize - 2));
}

static bool handleProfilePickerTap(int x, int y) {
    if (!app.showProfilePicker) return false;
    for (const auto& b : app.overlayButtons) {
        if (!pointInButton(b, x, y)) continue;
        if (b.key == "__add") {
            app.showKeyboard = true;
            app.kbBuffer.clear();
        } else if (b.key == "__close") {
            app.showProfilePicker = false;
        } else {
            switchProfile(b.key);
            app.showProfilePicker = false;
        }
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

// ---------------------------------------------------------------------------
// On-screen keyboard for entering a new profile name (ASCII, max 16 chars).
// ---------------------------------------------------------------------------

static const char* kbRow0 = "QWERTYUIOP";
static const char* kbRow1 = "ASDFGHJKL";
static const char* kbRow2 = "ZXCVBNM";
static const char* kbRow3 = "1234567890";

static void drawKeyboard(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    app.kbButtons.clear();
    double ow = std::min((double)L.W * 0.94, 980.0);
    double oh = 940;
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    drawTextCentered(cr, tr("Player name"), ox, oy + 10, ow, 46, settingsFontSize(), true);

    // Name preview box
    int ph = std::max(64, barButtonHeight() + 8);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_rectangle(cr, ox + 30, oy + 70, ow - 60, ph);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_set_line_width(cr, 2.0);
    cairo_stroke(cr);
    std::string shown = app.kbBuffer;
    if (shown.empty()) shown = tr("Player 2");
    cairo_set_source_rgb(cr, app.kbBuffer.empty() ? 0.55 : 0.0, app.kbBuffer.empty() ? 0.55 : 0.0, app.kbBuffer.empty() ? 0.52 : 0.0);
    drawTextCentered(cr, shown, ox + 40, oy + 74, ow - 80, ph - 8, std::max(24, app.uiFontSize), true);

    double keyH = 66;
    double keyW = (ow - 60 - 9 * 8) / 10.0;
    auto keyRow = [&](const char* chars, double y) {
        double total = (double)strlen(chars) * (keyW + 8) - 8;
        double kx = ox + (ow - total) / 2.0;
        for (const char* c = chars; *c; ++c) {
            std::string label(1, *c);
            RectButton b{label, (int)kx, (int)y, (int)keyW, (int)keyH, label};
            app.kbButtons.push_back(b);
            drawButton(cr, b, std::max(18, (int)buttonFont() - 2));
            kx += keyW + 8;
        }
    };
    double ky = oy + 90 + ph;
    keyRow(kbRow0, ky);
    keyRow(kbRow1, ky + keyH + 8);
    keyRow(kbRow2, ky + 2 * (keyH + 8));
    keyRow(kbRow3, ky + 3 * (keyH + 8));

    double by = ky + 4 * (keyH + 8);
    double bw = (ow - 60 - 2 * 8) / 3.0;
    RectButton space{"Space", (int)(ox + 30), (int)by, (int)bw, (int)keyH, "__space"};
    RectButton back{"\xE2\x8C\xAB", (int)(ox + 30 + bw + 8), (int)by, (int)bw, (int)keyH, "__back"};
    RectButton ok{"OK", (int)(ox + 30 + 2 * (bw + 8)), (int)by, (int)bw, (int)keyH, "__ok"};
    app.kbButtons.push_back(space); app.kbButtons.push_back(back); app.kbButtons.push_back(ok);
    drawButton(cr, space, std::max(16, (int)buttonFont() - 4));
    drawButton(cr, back, std::max(16, (int)buttonFont() - 4));
    drawButton(cr, ok, std::max(16, (int)buttonFont() - 4));
}

static bool handleKeyboardTap(int x, int y) {
    if (!app.showKeyboard) return false;
    for (const auto& b : app.kbButtons) {
        if (!pointInButton(b, x, y)) continue;
        if (b.key == "__space") {
            if (!app.kbBuffer.empty() && app.kbBuffer.back() != ' ' && app.kbBuffer.size() < 16) app.kbBuffer += ' ';
        } else if (b.key == "__back") {
            if (!app.kbBuffer.empty()) app.kbBuffer.pop_back();
        } else if (b.key == "__ok") {
            std::string name = sanitizeProfileName(app.kbBuffer);
            if (name.empty()) {
                app.uiStatus = tr("Enter a name first.");
            } else {
                bool created = createProfile(name);
                if (!created) {
                    app.uiStatus = tr("Name already exists.");
                } else {
                    app.showKeyboard = false;
                    switchProfile(name);
                }
            }
        } else if (app.kbBuffer.size() < 16) {
            app.kbBuffer += b.label;
        }
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

static bool handlePromotionTap(GtkWidget* widget, int x, int y) {
    if (app.pendingFrom < 0) return false;
    Layout L = computeLayout(widget);
    double ox = L.boardX + L.board * 0.1;
    double oy = L.boardY + L.board * 0.36;
    double ow = L.board * 0.8;
    double oh = std::max(190.0, L.board * 0.28);
    const char promos[4] = {'q','r','b','n'};
    for (int i = 0; i < 4; ++i) {
        double bx = ox + 18 + i * (ow - 36) / 4.0;
        double by = oy + 58;
        double bw = (ow - 52) / 4.0;
        double bh = oh - 76;
        if (x >= bx && x <= bx + bw && y >= by && y <= by + bh) {
            if (app.confirmMoves) beginMoveConfirm(app.pendingFrom, app.pendingTo, promos[i]);
            else commitHumanMove(app.pendingFrom, app.pendingTo, promos[i]);
            gtk_widget_queue_draw(app.area);
            return true;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Training mode: levels 1-3 (piece moves, captures, mate in one). Exercises
// come from data/lessons.json; answers are validated on the live board.
// ---------------------------------------------------------------------------

static std::vector<TrainingTask> g_lessons;

static int readJsonIntAfter(const std::string& text, size_t pos) {
    size_t p = text.find_first_of("-0123456789", pos);
    return p == std::string::npos ? 1 : std::atoi(text.c_str() + p);
}

// The lesson file keeps a fixed key order per object: level, type, fen,
// title, text, steps - so a small sequential scanner is enough. Steps are
// objects with the keys move, reply, note.
static void parseLessonsJson(const std::string& text) {
    unsigned int pos = 0;
    for (;;) {
        size_t lv = text.find("\"level\"", pos);
        if (lv == std::string::npos) break;
        // Everything up to the next level belongs to this exercise.
        size_t nextLv = text.find("\"level\"", lv + 7);
        size_t limit = (nextLv == std::string::npos) ? text.size() : nextLv;
        pos = (unsigned int)(lv + 7);
        TrainingTask t;
        t.level = clampInt(readJsonIntAfter(text, pos), 1, 7);

        size_t tp = text.find("\"type\"", pos);
        if (tp == std::string::npos || tp > limit) break;
        pos = (unsigned int)(tp + 6);
        if (!readJsonString(text, pos, t.type)) break;
        if (t.type != "mate1" && t.type != "sequence") continue;  // outdated entry

        size_t fe = text.find("\"fen\"", pos);
        if (fe == std::string::npos || fe > limit) break;
        pos = (unsigned int)(fe + 5);
        if (!readJsonString(text, pos, t.fen)) break;

        size_t ti = text.find("\"title\"", pos);
        if (ti != std::string::npos && ti < limit) {
            pos = (unsigned int)(ti + 7);
            if (!readJsonString(text, pos, t.title)) break;
        }

        size_t tx = text.find("\"text\"", pos);
        if (tx != std::string::npos && tx < limit) {
            pos = (unsigned int)(tx + 6);
            if (!readJsonString(text, pos, t.text)) break;
        }

        size_t st = text.find("\"steps\"", pos);
        if (st != std::string::npos && st < limit) {
            size_t sp = text.find('[', st);
            size_t se = text.find(']', sp);
            if (sp == std::string::npos || se == std::string::npos) break;
            size_t ip = sp + 1;
            while (ip < se) {
                size_t mv = text.find("\"move\"", ip);
                if (mv == std::string::npos || mv > se) break;
                unsigned int mp = (unsigned int)(mv + 6);
                TrainStep step;
                if (!readJsonString(text, mp, step.move)) break;
                size_t rp = text.find("\"reply\"", mp);
                if (rp != std::string::npos && rp < se) {
                    unsigned int rq = (unsigned int)(rp + 7);
                    if (!readJsonString(text, rq, step.reply)) break;
                    ip = rq;
                }
                size_t np = text.find("\"note\"", ip);
                if (np != std::string::npos && np < se) {
                    unsigned int nq = (unsigned int)(np + 6);
                    if (!readJsonString(text, nq, step.note)) break;
                    ip = nq;
                }
                t.steps.push_back(step);
            }
            pos = (unsigned int)(se + 1);
        }
        g_lessons.push_back(t);
    }
}

static void loadLessons() {
    g_lessons.clear();
    std::ifstream f((home_dir() + "/data/lessons.json").c_str());
    if (f) {
        std::ostringstream os;
        os << f.rdbuf();
        parseLessonsJson(os.str());
        if (!g_lessons.empty()) return;
    }
    const EmbeddedAsset* asset = findEmbeddedAsset("data/lessons.json");
    if (asset && asset->size > 0)
        parseLessonsJson(std::string(reinterpret_cast<const char*>(asset->data), asset->size));
}

static void startTrainingPicker() {
    if (g_lessons.empty()) loadLessons();
    app.showTrainPicker = true;
    app.showSettings = false;
    if (app.area) gtk_widget_queue_draw(app.area);
}

static const char* startFenLiteral() {
    return "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
}

static void loadTrainTask(size_t idx) {
    if (idx >= app.trainTasks.size()) { app.trainTaskIdx = idx; return; }
    app.trainTaskIdx = idx;
    const TrainingTask& t = app.trainTasks[idx];
    std::string fen = (t.fen == "start" || t.fen.empty()) ? startFenLiteral() : t.fen;
    if (!app.game.loadFen(fen)) {
        // skip a broken exercise
        if (idx + 1 < app.trainTasks.size()) loadTrainTask(idx + 1);
        else app.trainTaskIdx = app.trainTasks.size();
        return;
    }

    app.selected = -1;
    app.hintFrom = app.hintTo = -1;
    app.trainStepIdx = 0;
    app.trainWrongTries = 0;
    app.showTrainDone = false;
    app.uiStatus.clear();
}

static void startTrainingLevel(int level) {
    if (g_lessons.empty()) loadLessons();
    app.game.save();  // keep the current game; it is restored on exit
    app.engine.stop();
    if (app.trainReplyTimer) { g_source_remove(app.trainReplyTimer); app.trainReplyTimer = 0; }
    app.trainPendingReply.clear();
    app.showTrainDone = false;
    app.trainLevel = clampInt(level, 1, 7);
    app.trainTasks.clear();
    for (const auto& t : g_lessons) if (t.level == app.trainLevel) app.trainTasks.push_back(t);
    app.trainTaskIdx = 0;
    app.trainMode = true;
    app.showTrainPicker = false;
    app.showSettings = false;
    app.selected = -1;
    app.hintFrom = app.hintTo = -1;
    clearPendingMoveConfirm();
    app.uiStatus.clear();
    if (!app.trainTasks.empty()) loadTrainTask(0);
    else app.trainTasks.clear();
    if (app.area) gtk_widget_queue_draw(app.area);
}

static void exitTraining() {
    if (app.trainReplyTimer) { g_source_remove(app.trainReplyTimer); app.trainReplyTimer = 0; }
    app.trainPendingReply.clear();
    app.showTrainDone = false;
    app.trainMode = false;
    bool resumed = app.game.load();
    app.game.retranslateStatus(resumed);
    updateGameOverPopup();
    app.uiStatus.clear();
    scheduleEngineTurn();
    if (app.area) gtk_widget_queue_draw(app.area);
}

// The exercise the player is working on: a scripted exercise shows the note
// of the current step, a mate exercise the instruction of the exercise.
static std::string trainTaskText() {
    size_t idx = app.trainTaskIdx;
    if (idx >= app.trainTasks.size())
        return tr("Level complete! Press Exit Training.");
    const TrainingTask& t = app.trainTasks[idx];
    if (t.type == "sequence" && !t.steps.empty()) {
        size_t step = std::min(app.trainStepIdx, t.steps.size() - 1);
        std::ostringstream os;
        os << tr("Step") << " " << (step + 1) << "/" << t.steps.size() << ": " << t.steps[step].note;
        return os.str();
    }
    std::ostringstream os;
    os << tr("Task") << " " << (idx + 1) << "/" << app.trainTasks.size()
       << ": " << t.text;
    return os.str();
}

// Name of the exercise plus its position in the level (small print).
static std::string trainLessonTitle() {
    size_t idx = app.trainTaskIdx;
    if (idx >= app.trainTasks.size()) return "";
    std::ostringstream os;
    os << app.trainTasks[idx].title << "  ·  " << tr("Lesson") << " " << (idx + 1)
       << "/" << app.trainTasks.size();
    return os.str();
}

// Plays the scripted answer of the opponent and moves on to the next step of
// the exercise (or to the next exercise when the sequence is finished).
static gboolean trainContinueDue(gpointer) {
    app.trainReplyTimer = 0;
    if (!app.trainMode) return FALSE;
    std::string rep = app.trainPendingReply;
    app.trainPendingReply.clear();
    if (rep.size() >= 4) app.game.makeUciMove(rep);
    if (app.trainTaskIdx < app.trainTasks.size()) {
        const TrainingTask& t = app.trainTasks[app.trainTaskIdx];
        app.trainStepIdx++;
        if (app.trainStepIdx >= t.steps.size()) {
            // The exercise is done: the child chooses to repeat it or to
            // move on to the next one.
            app.uiStatus = tr("Lesson complete!");
            if (app.trainTaskIdx + 1 >= app.trainTasks.size()) {
                app.trainDone[app.trainLevel - 1] = true;
                saveAppSettings();
            }
            app.showTrainDone = true;
        }
    }
    if (app.area) gtk_widget_queue_draw(app.area);
    return FALSE;
}

// Validates the attempted training move. A scripted exercise expects the
// exact move of the current step; a wrong move is refused with a message
// (from the second try on the target square is marked). A mate exercise
// accepts any move that mates.
static void trainTryMove(int from, int to, char promo) {
    if (app.trainTaskIdx >= app.trainTasks.size()) return;
    const TrainingTask& t = app.trainTasks[app.trainTaskIdx];

    if (t.type == "sequence") {
        if (app.trainStepIdx >= t.steps.size()) return;
        const TrainStep& st = t.steps[app.trainStepIdx];
        if (st.move.size() < 4) return;
        int mf = parse_square(st.move.substr(0, 2));
        int mt = parse_square(st.move.substr(2, 2));
        // A scripted move may end with the promotion piece (e.g. "d7d8q").
        char wantPromo = st.move.size() >= 5 ? (char)std::tolower((unsigned char)st.move[4]) : 0;
        char gotPromo = promo ? (char)std::tolower((unsigned char)promo) : 0;
        bool promoOk = (wantPromo == 0) || (gotPromo == wantPromo);
        if (from != mf || to != mt || !promoOk) {
            // Wrong move: nothing is played, the child simply tries again.
            app.trainWrongTries++;
            app.uiStatus = tr("Not quite - try again.");
            if (app.area) gtk_widget_queue_draw(app.area);
            return;
        }
        if (!app.game.makeMove(from, to, promo)) return;
        app.selected = -1;
        app.uiStatus = tr("Correct!");
        app.trainPendingReply = st.reply;
        if (app.trainReplyTimer) g_source_remove(app.trainReplyTimer);
        // The child gets a moment to see the move before the answer comes.
        app.trainReplyTimer = g_timeout_add(1600, trainContinueDue, nullptr);
        if (app.area) gtk_widget_queue_draw(app.area);
        return;
    }

    // Mate in one: every move that mates is accepted.
    if (!app.game.makeMove(from, to, promo)) return;
    bool ok = app.game.isCheckmate();
    if (ok) {
        app.uiStatus = tr("Correct!");
        app.trainWrongTries = 0;
        if (app.trainTaskIdx + 1 >= app.trainTasks.size()) {
            app.trainDone[app.trainLevel - 1] = true;
            saveAppSettings();
        }
        // Keep the mating position on the board and let the child choose
        // what happens next.
        app.showTrainDone = true;
    } else {
        app.game.undo();
        app.selected = -1;
        app.trainWrongTries++;
        app.uiStatus = tr("Not quite - try again.");
    }
    if (app.area) gtk_widget_queue_draw(app.area);
}

static void drawTrainPicker(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    app.trainButtons.clear();
    double ow = std::min((double)L.W * 0.9, 900.0);
    double oh = std::min((double)L.H * 0.9, 800.0);
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);
    drawTextCentered(cr, tr("Training"), ox, oy + 12, ow, std::max(56, settingsFontSize() + 14), settingsFontSize() + 6, true);

    struct { const char* key; const char* en; } levels[] = {
        {"__lv1", "Level 1 - Mate in one"},
        {"__lv2", "Level 2 - Openings"},
        {"__lv3", "Level 3 - Tactics"},
        {"__lv4", "Level 4 - Middlegame"},
        {"__lv5", "Level 5 - Endgame"},
        {"__lv6", "Level 6 - Gambits"},
        {"__lv7", "Level 7 - Advantage"},
    };
    int y = (int)(oy + 110);
    // Seven level buttons plus the close button must fit the ~800px panel
    // even with the largest UI font, so the button height is capped here.
    int bh = std::min(72, std::max(64, barButtonHeight() + 6));
    double fs = std::max(20, settingsFontSize() - 10);
    for (int i = 0; i < 7; ++i) {
        std::string label = tr(levels[i].en);
        int count = 0;
        for (const auto& t : g_lessons) if (t.level == i + 1) count++;
        if (count > 0) {
            std::ostringstream os;
            os << " (" << count << " " << tr("lessons") << ")";
            label += os.str();
        }
        if (app.trainDone[i]) label += " " + tr("done");
        RectButton b{label, (int)(ox + 40), y, (int)(ow - 80), bh, levels[i].key};
        app.trainButtons.push_back(b);
        app.overlayButtons.push_back(b);
        drawButton(cr, b, fs);
        y += bh + 10;
    }
    RectButton close{tr("Close Settings"), (int)(ox + 40), y + 10, (int)(ow - 80), bh, "__tclose"};
    app.trainButtons.push_back(close);
    app.overlayButtons.push_back(close);
    drawButton(cr, close, fs);
}

// Small panel after a finished exercise: the child chooses to repeat the
// exercise or to move on to the next one (no auto-advance).
static void drawTrainDone(cairo_t* cr, const Layout& L) {
    app.overlayButtons.clear();
    app.trainButtons.clear();
    double ow = std::min((double)L.W * 0.8, 660.0);
    double oh = 330.0;
    double ox = (L.W - ow) / 2.0;
    double oy = (L.H - oh) / 2.0;
    cairo_set_source_rgb(cr, 0.94, 0.94, 0.90);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_set_line_width(cr, 4.0);
    cairo_stroke(cr);

    size_t next = app.trainTaskIdx + 1;
    bool hasNext = next < app.trainTasks.size();
    std::string title = hasNext ? tr("Lesson complete!") : tr("Level complete!");
    double fs = std::max(20, settingsFontSize() - 10);
    drawTextCentered(cr, title, ox, oy + 20, ow, std::max(64, settingsFontSize() + 16), settingsFontSize() + 4, true);
    drawTextCentered(cr, trainLessonTitle(), ox, oy + 96, ow, 44, std::max(18, settingsFontSize() - 12), false);

    int bw = 250;
    int bh = std::max(72, barButtonHeight() + 6);
    int y = (int)(oy + oh - bh - 34);
    if (hasNext) {
        RectButton retry{tr("Try again"), (int)(ox + 36), y, bw, bh, "__tretry"};
        RectButton nextB{tr("Next lesson"), (int)(ox + ow - 36 - bw), y, bw, bh, "__tnext"};
        app.trainButtons.push_back(retry);
        app.trainButtons.push_back(nextB);
        app.overlayButtons.push_back(retry);
        app.overlayButtons.push_back(nextB);
        drawButton(cr, retry, fs);
        drawButton(cr, nextB, fs);
    } else {
        RectButton retry{tr("Try again"), (int)(ox + ((ow - bw) / 2)), y, bw, bh, "__tretry"};
        app.trainButtons.push_back(retry);
        app.overlayButtons.push_back(retry);
        drawButton(cr, retry, fs);
    }
}

static bool handleTrainTap(int x, int y) {
    if (app.showTrainDone) {
        for (const auto& b : app.trainButtons) {
            if (!pointInButton(b, x, y)) continue;
            if (b.key == "__tretry") {
                app.showTrainDone = false;
                loadTrainTask(app.trainTaskIdx);
            } else if (b.key == "__tnext") {
                app.showTrainDone = false;
                size_t n = app.trainTaskIdx + 1;
                if (n < app.trainTasks.size()) loadTrainTask(n);
            }
            gtk_widget_queue_draw(app.area);
            return true;
        }
        // While the panel is open only the exit button passes through.
        for (const auto& b : app.hintButtons) {
            if (pointInButton(b, x, y) && b.key == "__trainexit") {
                exitTraining();
                gtk_widget_queue_draw(app.area);
                return true;
            }
        }
        return true;
    }
    if (app.showTrainPicker) {
        for (const auto& b : app.trainButtons) {
            if (!pointInButton(b, x, y)) continue;
            if (b.key == "__lv1") startTrainingLevel(1);
            else if (b.key == "__lv2") startTrainingLevel(2);
            else if (b.key == "__lv3") startTrainingLevel(3);
            else if (b.key == "__lv4") startTrainingLevel(4);
            else if (b.key == "__lv5") startTrainingLevel(5);
            else if (b.key == "__lv6") startTrainingLevel(6);
            else if (b.key == "__lv7") startTrainingLevel(7);
            else if (b.key == "__tclose") app.showTrainPicker = false;
            gtk_widget_queue_draw(app.area);
            return true;
        }
        return true;
    }
    if (app.trainMode) {
        for (const auto& b : app.hintButtons) {
            if (pointInButton(b, x, y)) {
                if (b.key == "__trainexit") exitTraining();
                gtk_widget_queue_draw(app.area);
                return true;
            }
        }
    }
    return false;
}

static bool pointInButton(const RectButton& b, int x, int y) {
    return x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h;
}

static void startNewGameNow() {
    app.uiStatus.clear();
    clearEvalState();
    app.resigned = false;
    app.resignedMessage.clear();
    app.showGameOver = false;
    app.gameOverText.clear();
    app.confirmNew = false;
    app.confirmResign = false;
    app.showSettings = false;
    app.settingsPage = 0;
    app.reviewMode = false;
    app.reviewPly = 0;
    app.hintFrom = app.hintTo = -1;
    clearPendingMoveConfirm();
    app.game.reset();
    app.selected = -1;
    app.pendingFrom = app.pendingTo = -1;
    app.game.save();
    scheduleEngineTurn();
}

static bool handleConfirmTap(int x, int y) {
    if (!app.confirmNew) return false;
    for (const auto& b : app.overlayButtons) {
        if (!pointInButton(b, x, y)) continue;
        if (b.label == tr("Cancel")) app.confirmNew = false;
        else if (b.label == tr("New")) startNewGameNow();
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

// The side to move resigns: the game ends, the loss is counted and the
// game-over popup shows the result.
static void doResign() {
    bool whiteResigned = app.game.whiteToMove();
    app.resigned = true;
    app.confirmResign = false;
    app.resignedMessage = tr(whiteResigned ? "White resigned. " : "Black resigned. ") +
                          trSide(!whiteResigned) + tr(" wins.");
    if (!app.game.scored) {
        app.game.scored = true;
        countScore(humanResultFor(whiteResigned ? "0-1" : "1-0"));
        app.game.save();
        exportPGN();
    }
    clearPendingMoveConfirm();
    app.selected = -1;
    app.pendingFrom = app.pendingTo = -1;
    app.hintFrom = app.hintTo = -1;
    app.showGameOver = true;
    app.gameOverText = app.resignedMessage;
    gtk_widget_queue_draw(app.area);
}

static bool handleResignTap(int x, int y) {
    if (!app.confirmResign) return false;
    for (const auto& b : app.overlayButtons) {
        if (!pointInButton(b, x, y)) continue;
        if (b.label == tr("Cancel")) app.confirmResign = false;
        else if (b.label == tr("Resign")) doResign();
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

static bool handleMoveConfirmTap(int x, int y) {
    if (!app.showMoveConfirm) return false;
    for (const auto& b : app.overlayButtons) {
        if (!pointInButton(b, x, y)) continue;
        if (b.label == tr("Cancel")) clearPendingMoveConfirm();
        else if (b.label == tr("Confirm")) commitHumanMove(app.confirmFrom, app.confirmTo, app.confirmPromotion);
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

static bool handleReviewTap(int x, int y) {
    if (!app.reviewMode) return false;
    for (const auto& b : app.reviewButtons) {
        if (!pointInButton(b, x, y)) continue;
        int total = (int)app.game.uciMoves().size();
        if (b.label == tr("Prev")) app.reviewPly = clampInt(app.reviewPly - 1, 0, total);
        else if (b.label == tr("Next")) app.reviewPly = clampInt(app.reviewPly + 1, 0, total);
        else if (b.label == tr("Exit Review")) { app.reviewMode = false; app.reviewPly = 0; }
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return false;
}

static bool handleGameOverTap(int x, int y) {
    if (!app.showGameOver) return false;
    for (const auto& b : app.overlayButtons) {
        if (!pointInButton(b, x, y)) continue;
        if (b.label == tr("New")) startNewGameNow();
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

static bool handleSettingsTap(int x, int y) {
    if (!app.showSettings) return false;
    for (const auto& b : app.overlayButtons) {
        if (!pointInButton(b, x, y)) continue;
        bool locked = gameSetupLocked();

        if (app.settingsPage == 2) {
            const std::string k = buttonKey(b);
            if (k == "__hprev") { if (app.historyPage > 0) app.historyPage--; }
            else if (k == "__hnext") { if ((app.historyPage + 1) * kHistoryPerPage < (int)app.historyFiles.size()) app.historyPage++; }
            else if (k.rfind("__pg", 0) == 0) {
                int n = std::atoi(k.c_str() + 4);
                int idx = app.historyPage * kHistoryPerPage + n;
                if (idx < (int)app.historyFiles.size()) {
                    int plies = loadPgnFile(games_dir() + "/" + app.historyFiles[idx]);
                    if (plies > 0) {
                        app.showSettings = false;
                        app.reviewMode = true;
                        app.reviewPly = plies;
                        app.uiStatus = tr("Loaded") + " " + std::to_string(plies) + " " + tr("plies") + ".";
                    } else {
                        app.uiStatus = tr("Could not load PGN.");
                    }
                }
            } else if (k == "Back" || k == "Close Settings") {
                app.settingsPage = 0;
                if (k == "Close Settings") app.showSettings = false;
            }
            gtk_widget_queue_draw(app.area);
            return true;
        }

        if (app.settingsPage == 1) {
            if (buttonKey(b) == "Back") app.settingsPage = 0;
            else if (buttonKey(b) == "Close Settings") { app.showSettings = false; app.settingsPage = 0; }
            else if (buttonKey(b) == "Save" || buttonKey(b) == "Load" || buttonKey(b) == "Del") {
                // The slot number is the trailing token of the drawn label.
                size_t sp = b.label.find_last_of(' ');
                int n = std::atoi(sp == std::string::npos ? b.label.c_str() : b.label.c_str() + sp + 1);
                if (buttonKey(b) == "Save") { if (n >= 1 && n <= 5) saveSlot(n); }
                else if (buttonKey(b) == "Load") { if (n >= 1 && n <= 5) loadSlot(n); }
                else { if (n >= 1 && n <= 5) deleteSlot(n); }
            }
            saveAppSettings();
            gtk_widget_queue_draw(app.area);
            return true;
        }

        if (buttonKey(b) == "Coordinates") app.showCoordinates = !app.showCoordinates;
        else if (buttonKey(b) == "Move List") app.showMoveList = !app.showMoveList;
        else if (buttonKey(b) == "Font -") app.uiFontSize = clampInt(app.uiFontSize - 2, 14, 50);
        else if (buttonKey(b) == "Font +") app.uiFontSize = clampInt(app.uiFontSize + 2, 14, 50);
        else if (buttonKey(b) == "Engine" && !locked) {
            if (app.engineMode == EngineMode::Off) app.engineMode = EngineMode::Black;
            else if (app.engineMode == EngineMode::Black) app.engineMode = EngineMode::White;
            else app.engineMode = EngineMode::Off;
            applyBoardOrientation();
        } else if (buttonKey(b) == "Elo -" && !locked) {
            app.engineEloIndex = clampInt(app.engineEloIndex - 1, 0, (int)app.engineElos.size() - 1);
        } else if (buttonKey(b) == "Elo +" && !locked) {
            app.engineEloIndex = clampInt(app.engineEloIndex + 1, 0, (int)app.engineElos.size() - 1);
        } else if (buttonKey(b) == "Restart Engine") {
            app.engine.stop();
            app.uiStatus = tr("Engine restarted.");
        } else if (buttonKey(b) == "Confirm Moves") {
            app.confirmMoves = !app.confirmMoves;
        } else if (buttonKey(b) == "Save / Load") {
            app.settingsPage = 1;
        } else if (buttonKey(b) == "History") {
            enterHistoryPage();
            app.settingsPage = 2;
        } else if (buttonKey(b) == "Training") {
            startTrainingPicker();
        } else if (buttonKey(b) == "PlayerName") {
            app.showProfilePicker = true;
        } else if (buttonKey(b) == "Review Game") {
            app.reviewMode = true;
            app.reviewPly = (int)app.game.uciMoves().size();
            app.showSettings = false;
            app.selected = -1;
            app.hintFrom = app.hintTo = -1;
            app.uiStatus = tr("Review mode. ");
        } else if (buttonKey(b) == "Pieces") {
            app.pieceSet = (app.pieceSet + 1) % 3;
            freePieceImages();
            loadPieceImages();
            app.uiStatus = tr("Piece set: ") + pieceSetLabel();
        } else if (buttonKey(b) == "Flip") {
            app.flipMode = (app.flipMode + 1) % 3;
            applyBoardOrientation();
            app.uiStatus = tr("Board flip: ") + flipModeLabel();
        } else if (buttonKey(b) == "Language") {
            g_language = g_language == 0 ? 1 : 0;
            app.game.retranslateStatus(false);
            app.uiStatus = tr("Language") + ": " + languageLabel();
        } else if (buttonKey(b) == "Reset Score") {
            app.scoreW = app.scoreL = app.scoreD = 0;
            app.uiStatus = tr("Score reset.");
        }
        else if (buttonKey(b) == "Close Settings") { app.showSettings = false; app.settingsPage = 0; }
        saveAppSettings();
        gtk_widget_queue_draw(app.area);
        return true;
    }
    return true;
}

static void clickButton(const std::string& label) {
    app.uiStatus.clear();
    if (label == "New") {
        app.confirmNew = true;
        app.settingsPage = 0;
        app.showSettings = false;
        app.showGameOver = false;
        app.overlayButtons.clear();
    } else if (label == "Undo") {
        if (app.reviewMode) { app.uiStatus = tr("Exit review mode before undo."); gtk_widget_queue_draw(app.area); return; }
        app.resigned = false;
        app.resignedMessage.clear();
        app.showGameOver = false;
        app.gameOverText.clear();
        app.hintFrom = app.hintTo = -1;
        clearEvalState();
        app.game.undo(); app.game.save(); app.selected = -1;
        if (engineShouldMove()) { app.game.undo(); app.game.save(); }
    } else if (label == "Resign") {
        if (app.reviewMode) { app.uiStatus = tr("Exit review mode before resigning."); gtk_widget_queue_draw(app.area); return; }
        if (app.game.uciMoves().empty()) { app.uiStatus = tr("Nothing to resign yet."); gtk_widget_queue_draw(app.area); return; }
        app.showSettings = false;
        app.confirmNew = false;
        app.confirmResign = true;
        app.overlayButtons.clear();
    } else if (label == "Settings") {
        app.showSettings = true;
        app.settingsPage = 0;
        app.confirmNew = false;
        app.showGameOver = false;
        app.overlayButtons.clear();
    } else if (label == "Exit") {
        app.game.save();
        saveAppSettings();
        saveGlobalConfig();
        app.engine.stop();
        freePieceImages();
        gtk_main_quit();
        return;
    }
    gtk_widget_queue_draw(app.area);
}

static gboolean on_button(GtkWidget* widget, GdkEventButton* ev, gpointer) {
    if (ev->button != 1) return FALSE;
    int x = (int)ev->x, y = (int)ev->y;

    if (handleKeyboardTap(x, y)) return TRUE;
    if (handleProfilePickerTap(x, y)) return TRUE;
    if (handleTrainTap(x, y)) return TRUE;
    if (handleGameOverTap(x, y)) return TRUE;
    if (handleResignTap(x, y)) return TRUE;
    if (handleConfirmTap(x, y)) return TRUE;
    if (handleMoveConfirmTap(x, y)) return TRUE;
    if (handleSettingsTap(x, y)) return TRUE;
    if (handlePromotionTap(widget, x, y)) return TRUE;
    if (handleReviewTap(x, y)) return TRUE;

    for (const auto& b : app.hintButtons) {
        if (pointInButton(b, x, y)) {
            requestHint();
            // requestHint only updates state; the result must be repainted.
            gtk_widget_queue_draw(app.area);
            return TRUE;
        }
    }
    for (const auto& b : app.buttons) {
        if (pointInButton(b, x, y)) {
            clickButton(buttonKey(b));
            return TRUE;
        }
    }
    if (app.reviewMode) return TRUE;
    if (app.resigned) return TRUE;
    if (app.showGameOver) return TRUE;
    if (engineShouldMove()) return TRUE;
    if (app.trainMode && !app.game.whiteToMove()) {
        // Waiting for the scripted answer: board taps are ignored (the child
        // must not be able to pick up or move the black pieces).
        return TRUE;
    }
    int s = boardSquareFromXY(widget, x, y);
    if (s < 0) return FALSE;
    char p = app.game.pieceAt(s);
    bool sideWhite = app.game.whiteToMove();
    if (app.trainMode && app.selected < 0 && p != '.' && is_white_piece(p) == sideWhite) {
        // A new try starts: the feedback of the previous one has been read.
        app.uiStatus.clear();
    }
    if (app.selected < 0) {
        if (p != '.' && is_white_piece(p) == sideWhite) app.selected = s;
    } else {
        if (s == app.selected) app.selected = -1;
        else if (p != '.' && is_white_piece(p) == sideWhite) app.selected = s;
        else {
            if (app.game.needsPromotionChoice(app.selected, s)) {
                app.pendingFrom = app.selected;
                app.pendingTo = s;
            } else {
                bool legalDest = false;
                for (const auto& m : app.game.legalMovesFrom(app.selected)) if (m.to == s && !m.promotion) { legalDest = true; break; }
                if (!legalDest) app.uiStatus = tr("Illegal move.");
                else if (app.confirmMoves) beginMoveConfirm(app.selected, s, 0);
                else commitHumanMove(app.selected, s, 0);
            }
        }
    }
    gtk_widget_queue_draw(app.area);
    return TRUE;
}

static gboolean on_delete(GtkWidget*, GdkEvent*, gpointer) {
    app.game.save();
    saveAppSettings();
    app.engine.stop();
    freePieceImages();
    gtk_main_quit();
    return TRUE;
}

int main(int argc, char** argv) {
    g_executable_dir = executable_dir(argc > 0 ? argv[0] : nullptr);
    setup_embedded_assets();

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--reset") {
            unlink(save_path().c_str());
        }
    }

    gtk_init(&argc, &argv);
    loadGlobalConfig();
    g_profile = lastProfile;
    saveGlobalConfig();
    loadAppSettings();
    applyBoardOrientation();
    loadOpenings();
    bool resumed = app.game.load();
    app.game.retranslateStatus(resumed);
    updateGameOverPopup();
    // If the app was closed while waiting for the engine reply, resume that
    // turn now (with the usual pause so the board settles first).
    scheduleEngineTurn();

    // Automation hook for the smoke test: KINDLECHESS_TEST_OPEN opens an
    // overlay right after startup (settings / resign / gameover).
    const char* testOpen = std::getenv("KINDLECHESS_TEST_OPEN");
    if (testOpen && *testOpen) {
        std::string what(testOpen);
        if (what == "settings") app.showSettings = true;
        else if (what == "hint") {
            requestHint();
        } else if (what == "picker") {
            app.showSettings = true;
            app.showProfilePicker = true;
        } else if (what == "keyboard") {
            app.showSettings = true;
            app.showProfilePicker = true;
            app.showKeyboard = true;
        } else if (what == "train") {
            startTrainingPicker();
        } else if (what == "trainsolve") {
            startTrainingLevel(1);
            if (!app.trainTasks.empty()) trainTryMove(parse_square("a1"), parse_square("a8"));
        } else if (what == "trainwrong") {
            startTrainingLevel(1);
            // A legal but wrong move: the feedback line must show up.
            if (!app.trainTasks.empty()) trainTryMove(parse_square("a1"), parse_square("a7"));
        } else if (what == "trainseq") {
            startTrainingLevel(2);
            if (!app.trainTasks.empty()) {
                const TrainingTask& t = app.trainTasks[0];
                for (size_t i = 0; i < t.steps.size(); ++i) {
                    trainTryMove(parse_square(t.steps[i].move.substr(0, 2)),
                                 parse_square(t.steps[i].move.substr(2, 2)));
                    trainContinueDue(nullptr);   // play the scripted answer
                }
            }
        } else if (what == "trainwrongseq") {
            startTrainingLevel(2);
            if (!app.trainTasks.empty()) {
                const TrainingTask& t = app.trainTasks[0];
                if (!t.steps.empty()) {
                    // A wrong move: one square off the scripted one.
                    std::string mv = t.steps[0].move;
                    int from = parse_square(mv.substr(0, 2));
                    int to = (from >= 0) ? sq(row_of(from) - 1, file_of(from)) : -1;
                    trainTryMove(from, to);
                }
            }
        } else if (what == "mkprofile") {
            fprintf(stderr, "[dbg] createProfile('Na') -> %d\n", (int)createProfile("Na"));
            switchProfile("Na");
            fprintf(stderr, "[dbg] g_profile='%s'\n", g_profile.c_str());
            auto lst = loadProfileList();
            fprintf(stderr, "[dbg] list size=%zu:", lst.size());
            for (auto& n : lst) fprintf(stderr, " '%s'", n.c_str());
            fprintf(stderr, "\n");
            app.showSettings = true;
            app.showProfilePicker = true;
        } else if (what == "history") {
            app.showSettings = true;
            enterHistoryPage();
            app.settingsPage = 2;
        } else if (what == "resign") {
            if (!app.game.uciMoves().empty()) app.confirmResign = true;
        } else if (what == "resigndo") {
            if (!app.game.uciMoves().empty()) doResign();
        } else if (what == "gameover") {
            app.showGameOver = true;
            app.gameOverText = app.game.gameOverMessage().empty()
                ? "Game Over (test)" : app.game.gameOverMessage();
        }
    }

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "L:A_N:application_ID:org.kindlechess_PC:T");
    gtk_window_fullscreen(GTK_WINDOW(app.window));
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);

    app.area = gtk_drawing_area_new();
    gtk_widget_add_events(app.area, GDK_BUTTON_PRESS_MASK);
    gtk_container_add(GTK_CONTAINER(app.window), app.area);

    g_signal_connect(G_OBJECT(app.area), "expose-event", G_CALLBACK(on_draw), nullptr);
    g_signal_connect(G_OBJECT(app.area), "button-press-event", G_CALLBACK(on_button), nullptr);
    g_signal_connect(G_OBJECT(app.window), "delete-event", G_CALLBACK(on_delete), nullptr);
    g_signal_connect(G_OBJECT(app.window), "destroy", G_CALLBACK(gtk_main_quit), nullptr);

    gtk_widget_show_all(app.window);
    gtk_main();
    return 0;
}
