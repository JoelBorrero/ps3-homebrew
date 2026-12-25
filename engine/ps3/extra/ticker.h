/* A function that a thread of its own calls again and again (PS3 only; engine/ps3/extra is compiled only by apps that list
 * it). Kart Racer writes the audio port's blocks from it, so that the sound goes on while a frame takes long.
 * What the function shares with the rest of the program is only touched between ticker_lock and ticker_unlock: the thread
 * holds the same mutex around each call.
 * Errors print "ticker: error <call> <code>" (8 hex digits).
 * Byte order: nothing here is read or written as bytes. */
#ifndef ENGINE_PS3_EXTRA_TICKER_H
#define ENGINE_PS3_EXTRA_TICKER_H

/* Starts the thread, of a higher priority than the main one, which calls run and then sleeps for pause_us microseconds.
 * run must not print, wait or call the ticker. Returns 0, or -1 after printing the call that failed (or when a ticker runs
 * already, or run is NULL): then nothing runs, and the program has to call run itself. */
int ticker_start(void (*run)(void), unsigned pause_us);

/* Waits for a call that is going on, and keeps the next ones away until ticker_unlock. Not to be nested. Both do nothing
 * when no ticker runs. Main thread only. */
void ticker_lock(void);
void ticker_unlock(void);

/* Ends the thread, and waits for it: run is not called again. Not between ticker_lock and ticker_unlock. Does nothing when
 * no ticker runs. */
void ticker_stop(void);

#endif
