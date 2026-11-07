// Ersatz für INSTALL.EXE: legt beim ersten Start die Konfigurationsdateien an, die sonst das
// Installationsprogramm bzw. der Sound-Setup-Dialog schreibt.
#pragma once

namespace bs::install {

void ensure_config();

}  // namespace bs::install
