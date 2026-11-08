;; Bazooka Sue – Funktionen der Laufzeitschicht, auf die der SR-Ausgabecode verweist (x64).
;; Einträge aus external_procedures.sci und macros.inc. Implementierung: Phase 2.
extern SR_CheckTimer
extern SR_fpu_emulator_install
extern bs_int_stubs
extern bs_glue_init
extern bs_glue_exit
extern bs_glue_music_load
extern bs_glue_music_volume
extern bs_glue_music_start
extern bs_glue_stop_everything
extern bs_glue_music_stop
extern bs_glue_music_ended
extern bs_glue_music_unload
extern bs_glue_sample_load
extern bs_glue_sample_free
extern bs_glue_sample_play
extern bs_glue_sample_stop
extern bs_glue_stop_samples
extern bs_vm_hook
extern bs_hook_skip
extern bs_hook_13170
extern bs_hook_1DF30
extern bs_hook_28EE0
extern bs_hook_27710
extern bs_hook_27AA0
