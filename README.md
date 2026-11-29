# Quell (Android, C-first)

A read/watch-later shelf. All logic **and UI** are C (software-rendered, no UI toolkit); Java is a ~40-line bridge
(open URL, read clipboard). Original design: dark violet/coral, inspired by (not copied from) the Figma reference.

## Honest status
| Area | Status |
|---|---|
| FIFO queue, progress math, link validation, bulk preview, selection parser, session timer, library model + save/load | Implemented, **unit-tested on host** (`make test`, ASan/UBSan) |
| UI (Home, Library, Add, Detail, Link edit, Bulk review, Queue, Timer) | Implemented in C; **rendered and exercised on host** via `tools/shot.c` (taps, typing, enqueue, bulk). See `docs/screens/` |
| Text input via the **phone's own keyboard** (native `EditText` overlay: paste, clipboard chip, autocorrect, any language) | Implemented (`MainActivity.java`, `main.c`, `ui/app.c`); hand-off logic **unit-tested on host with a mock platform** (`tests/test_input.c`). **Not run on a device** |
| Performance (renderer rewrite, fling scrolling, idle = zero CPU) | Host benchmark: 10-15x faster per frame. **Not measured on a phone** |
| Android glue (`app/`): Gradle, CMake, NativeActivity, touch, blit, back key, URL-open + clipboard JNI | Written, **never compiled**: no Android SDK/NDK in the authoring sandbox. **No APK has been built or run on a device.** |
| `core/database.c` (SQLite) | Written, **not compiled, not used by the app**. The app persists via `core/model.c` (atomic text file in app-private storage). Spec asks for SQLite: still to do |
| Collections, Settings/Profile, cover images, Android notification when timer ends (in-app banner only), instrumented Android tests | **Not implemented** |

## Behaviour notes
- OPEN launches the exact URL stored on that chapter/episode (`ACTION_VIEW`). No provider scraping; links are manual or pasted.
- Opening/pausing never dequeues. Only **Done** removes an item (into history). Duplicates are skipped when enqueueing.
- Bulk links: paste from clipboard, preview, fix order with Swap, invalid links block saving, all-or-nothing apply.
- Progress for external sites can't be observed: use +10% / Done (manual). Quell can't stop other apps when the timer ends.
- Text input uses the system keyboard. Long-press Paste, the keyboard's clipboard suggestion and the Paste/Clear buttons all work.
  The built-in bitmap font is ASCII-only: non-ASCII characters (accents, CJK, emoji) are stored correctly and shown correctly *while editing*, but are drawn as `?` elsewhere in lists.

## Performance notes
- Native build is forced to `-O3` even for Gradle *debug* builds (they default to `-O0`, which made the software renderer ~5x slower).
- Renderer: solid spans for rect interiors (distance field only at corners), cached glyph bitmaps, integer blending, off-screen rows skipped, native RGBA byte order (no per-pixel swizzle).
- Loop: redraws only when something changed; sleeps when idle; 4 Hz wakeups only while a timer/toast is visible; momentum (fling) scrolling.

## Run tests / regenerate screenshots (host)
    make test
    gcc -std=c11 -o /tmp/shot tools/shot.c ui/*.c $(ls core/*.c | grep -v database) -lm && /tmp/shot   # writes /tmp/shots/*.ppm
    python3 tools/gen_font.py    # regenerates ui/font_data.h (Liberation Sans, SIL OFL)

## Build the APK (Android Studio: SDK 34 + NDK + CMake)
    ./gradlew assembleDebug && adb install app/build/outputs/apk/debug/app-debug.apk
Expect first-build fixes in the untested glue (the Java/JNI keyboard bridge is the most likely place).

## Queue design (DSA)
Circular array (`head`,`size`, index `(head+i)%cap`), doubling growth, checked allocation. Enqueue at rear, dequeue at front,
all O(1); remove/reorder O(n). Chosen for cache locality and O(1) random access for the UI list.
