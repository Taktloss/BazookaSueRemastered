// Abbildung von DOS-Pfaden auf das Host-Dateisystem.
//
// - Spielverzeichnis (nur lesen): die Originaldaten des Nutzers, z. B. die entpackte CD.
// - Speicherverzeichnis (lesen/schreiben): alles, was das Spiel anlegt oder ändert. Liegt eine
//   Datei dort, verdeckt sie die gleichnamige im Spielverzeichnis. Wird in eine Originaldatei
//   geschrieben, wird sie vorher dorthin kopiert (dos/int21.cpp: erst beim ersten Schreiben, nicht
//   schon beim Öffnen). Die Originaldaten bleiben unverändert.
//
// DOS-Namen werden ohne Rücksicht auf Groß-/Kleinschreibung verglichen (Großschreibung nach DOS
// für CP437). Host-Namen sind UTF-8; sie werden zum Vergleich nach CP437 umgesetzt, so wie
// tools/inventory/bs_extract.py sie aus CP437 erzeugt hat. Namen direkt in CP437 gehen auch (CD unter
// Linux eingehängt: dort liefert der Kernel die Bytes der CD, meist in Kleinbuchstaben). Laufwerksbuchstaben werden ignoriert:
// Jedes Laufwerk zeigt auf die Wurzel.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace bs::vfs {

void init(const std::filesystem::path &game_dir, const std::filesystem::path &save_dir);

// Vorhandene Datei suchen (zuerst im Speicherverzeichnis).
std::optional<std::filesystem::path> find(const char *dos_path);

// Datei nur im Speicherverzeichnis suchen.
std::optional<std::filesystem::path> find_saved(const char *dos_path);

// Ziel zum Anlegen/Schreiben im Speicherverzeichnis; Unterverzeichnisse werden angelegt.
// copy_original: vorhandene Originaldatei vorher dorthin kopieren.
std::optional<std::filesystem::path> writable(const char *dos_path, bool copy_original);

// Nur im Speicherverzeichnis löschen. false, wenn dort nichts liegt.
bool remove(const char *dos_path);

// Pfad unter dir, name mit '/' getrennt, Groß-/Kleinschreibung egal. Nicht Gefundenes: dir / name.
std::filesystem::path child(const std::filesystem::path &dir, const char *name);

// Host-Dateiname so, wie das Spiel ihn schreibt: CP437, Großbuchstaben.
std::string dos_name(const std::filesystem::path &file);
// Text aus Spieldaten (CP437) in Großbuchstaben nach DOS.
std::string dos_upper_text(const std::string &cp437);

// CP437 <-> UTF-8 (für Protokolle und Namen).
std::string cp437_to_utf8(const std::string &s);

}  // namespace bs::vfs
