/* exe/textentry.c — a text field is open: tell the platform (owner, 2026-11-20). Not a Game HLE
 * routine: an [[outside]] entry of analysis/hle/registry.toml, not counted in the cap, not in
 * check builds. Spec: docs/game/hle/exe/textentry.md.
 * Part of exe_hle.c, included there: one translation unit per module, never compiled alone.
 *
 * The input object's +0x48 (exe 0x47ecd0, vtable 0x4a158c) returns the character the keyboard
 * gave this frame (an index in the field's character set, or -1). Only the game's text fields
 * ask it (ReplayGallery's replay name: 0x10001b50, its state « waiting for a character »); no
 * race, menu or attract scenario calls it (the PC hot probes of 2026-11-20 and the console's
 * run75: 0 calls). Its call tells the platform that a field waits for text (hal_text_wanted: the
 * PS Vita opens its keyboard and types the result as keys); then it declines: the lifted code
 * runs, nothing of the game's state changes. */
static int text_47ecd0(void)
{
    hal_text_wanted();
    return 0;                                   /* declined: the lifted code answers */
}
