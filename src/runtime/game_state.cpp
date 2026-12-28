#include "runtime/game_state.h"

#include <csetjmp>
#include <cstdint>
#include <cstring>
#include <string>

#include <vector>

#include "audio/glue.h"
#include "cdaudio/player.h"
#include "dos/dos.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "platform/log.h"
#include "platform/pit.h"
#include "runtime/interrupts.h"
#include "runtime/memory.h"

extern "C" {
// Rekompilat und Brücke (src/runtime/bridge.asm).
extern uint32_t bs_timer_pending;
void bs_run_game(uint32_t *esp_slot);

// Von SR verlangte Symbole (docs/recomp.md §4.1).
uint32_t X86_InterruptFlag = 1;  // cli/sti des Spiels

[[noreturn]] void bs_fatal_unreachable(uint32_t id) {
    bs::log::fatal("Unerreichbarer Pfad im Rekompilat erreicht (Kennung %u)", id);
}
}

namespace bs::game {
namespace {

// Adressen im Datenobjekt, gesetzt vom Watcom-Startcode 0x550EC–0x552FE [B] (Disassembly):
constexpr uint32_t kStackTop1 = 0x911BC;    // ESP vor dem Aufruf von __InitRtns
constexpr uint32_t kMemTop = 0x911C0;       // anfangs ESP, später Segmentgrenze (lsl + 1)
constexpr uint32_t kCmdLine = 0x911C4;      // Zeiger auf die Befehlszeile
constexpr uint32_t kProgName = 0x911C8;     // Zeiger auf den Programmpfad (argv[0])
constexpr uint32_t kStackLow = 0x911D0;     // untere Stackgrenze (Ende der kopierten Texte)
constexpr uint32_t kStackTop0 = 0x911D4;    // ESP beim Programmstart
constexpr uint32_t kNo87 = 0x911EC;         // 1, wenn NO87= in der Umgebung steht
constexpr uint32_t kOsType = 0x911EE;       // 1 = DOS/4G (int 21h/FF00h liefert AL != 0)
constexpr uint32_t kOsSub = 0x911EF;        // 1, wenn DX|CX aus FF00h ungleich 0
constexpr uint32_t kEnvOffset = 0x911F1;   // Umgebungsblock: Offset (mit Selektor 0x911F5)
constexpr uint32_t kEnvSelector = 0x911F5;
constexpr uint32_t kDosMajor = 0x911F7;
constexpr uint32_t kDosMinor = 0x911F8;
// Der Startcode kopiert Befehlszeile und Programmpfad an den Anfang des Stackbereichs
// (0xAD8D4, auf 16 Byte aufgerundet).
constexpr uint32_t kTextArea = 0xAD8E0;
constexpr uint32_t kTextAreaEnd = 0xADCD4;  // dort beginnt der Stack eines Interrupt-Handlers

// Rücksprung aus exit_game quer durch Rekompilat und Assembler-Brücken. Unter Windows wickelt
// longjmp den Stack über Unwind-Daten ab, die die Brücken nicht haben; die GCC-Builtins springen
// ohne Abwicklung, wie longjmp unter Linux.
#ifdef _WIN32
void *g_exit_jump[5];
#define BS_SETJMP() __builtin_setjmp(g_exit_jump)
#define BS_LONGJMP() __builtin_longjmp(g_exit_jump, 1)
#else
std::jmp_buf g_exit_jump;
#define BS_SETJMP() setjmp(g_exit_jump)
#define BS_LONGJMP() std::longjmp(g_exit_jump, 1)
#endif
int g_runs = 0;
std::vector<uint8_t> g_code_image, g_data_image;  // Stand vor dem ersten Lauf

void snapshot_or_restore() {
    if (g_runs++ == 0) {
        g_code_image.assign(bs_code_begin, bs_code_end);
        g_data_image.assign(bs_obj3_base, stack_start);
        mem::checkpoint();
        return;
    }
    // Reihenfolge: erst nichts mehr aufrufen lassen (Vektoren), dann Ton (liest obj3), dann Speicher.
    interrupts::reset();
    audio::reset_glue();
    cdaudio::player::stop();
    pit::reset();
    dos::reset_files();
    dos::reset_dpmi();
    input::mouse::reset();
    input::clear_keys();
    std::memcpy(bs_code_begin, g_code_image.data(), g_code_image.size());
    std::memcpy(bs_obj3_base, g_data_image.data(), g_data_image.size());
    mem::restore();
    X86_InterruptFlag = 1;
    bs_timer_pending = 0;
    log::info("Programm neu gestartet (Speicher zurückgesetzt)");
}
int g_exit_code = 0;
bool g_quit = false;
uint32_t g_esp = 0;

void setup_watcom_startup(const StartParams &p) {
    const uint32_t esp = mem::lin(stack_start);

    // Texte wie im Startcode: Befehlszeile, zwei Nullbytes, dann ab dem zweiten der Programmpfad.
    uint8_t *area = mem::obj3_ptr(kTextArea);
    const size_t need = p.cmdline.size() + 2 + p.program_path.size() + 1;
    if (kTextArea + need > kTextAreaEnd) log::fatal("Befehlszeile zu lang");
    std::memcpy(area, p.cmdline.data(), p.cmdline.size());
    area[p.cmdline.size()] = 0;
    area[p.cmdline.size() + 1] = 0;
    const uint32_t name_off = uint32_t(p.cmdline.size()) + 1;
    std::memcpy(area + name_off, p.program_path.c_str(), p.program_path.size() + 1);

    mem::obj3<uint32_t>(kCmdLine) = mem::obj3_lin(kTextArea);
    mem::obj3<uint32_t>(kProgName) = mem::obj3_lin(kTextArea) + name_off;
    mem::obj3<uint32_t>(kStackLow) = mem::obj3_lin(kTextArea) + name_off +
                                     uint32_t(p.program_path.size()) + 1;
    mem::obj3<uint32_t>(kStackTop0) = esp;
    mem::obj3<uint32_t>(kStackTop1) = esp;
    mem::obj3<uint32_t>(kMemTop) = esp;
    mem::obj3<uint16_t>(kNo87) = 0;
    mem::obj3<uint8_t>(kOsType) = 1;
    mem::obj3<uint8_t>(kOsSub) = 0;
    mem::obj3<uint8_t>(kDosMajor) = 6;  // MS-DOS 6.22 [V]: Wert ohne Belang für das Spiel?
    mem::obj3<uint8_t>(kDosMinor) = 22;

    // Umgebungsblock im DOS-Format: "NAME=WERT\0" …, "\0", Anzahl (Wort), Programmpfad "\0".
    // Die Init-Routine 0x5DA4D liest ihn über fs:[0x911F1]; SR übersetzt den Zugriff ohne
    // Segment [B], also muss der Offset eine lineare Adresse sein.
    std::string env;
    for (const auto &e : p.environment) env += e, env.push_back('\0');
    env.push_back('\0');
    env += std::string("\x01\x00", 2) + p.program_path;
    env.push_back('\0');
    const uint32_t env_lin = mem::alloc_block(uint32_t(env.size()));
    if (env_lin == 0) log::fatal("Kein Speicher für die Umgebung");
    std::memcpy(mem::ptr(env_lin), env.data(), env.size());
    mem::obj3<uint32_t>(kEnvOffset) = env_lin;
    mem::obj3<uint16_t>(kEnvSelector) = 0;

    g_esp = esp;
}

}  // namespace

uint32_t *esp_slot() { return &g_esp; }

int run(const StartParams &params) {
    snapshot_or_restore();
    setup_watcom_startup(params);
    if (BS_SETJMP() == 0) {
        bs_run_game(&g_esp);
        log::warn("main_ ist ohne exit zurückgekehrt");
    }
    return g_exit_code;
}

void exit_game(int code) {
    g_exit_code = code;
    BS_LONGJMP();
}

void quit_app() {
    g_quit = true;
    exit_game(0);
}

bool quit_requested() { return g_quit; }

}  // namespace bs::game
