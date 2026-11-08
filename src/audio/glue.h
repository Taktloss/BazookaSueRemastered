// Sound-Glue: ersetzt die Einsprünge der Soundbibliothek (docs/sound.md §4).
#pragma once

namespace bs::audio {

// Zwischen zwei Programmläufen: Ton aus, Mixer und Musik schließen, geladene Samples vergessen.
// Muss vor dem Zurücksetzen des Datensegments laufen (liest das Flag „Sound aktiv“).
void reset_glue();

}  // namespace bs::audio
