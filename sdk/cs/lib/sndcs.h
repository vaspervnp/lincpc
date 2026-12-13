/* sndcs.h - the C side of LinCPC.Audio (LinCPC.Audio.cs): notes from a place inside an array */
#include <snd.h>

int sndcs_play(int channel, char *notes, int from, int count)
{
    return snd_play(channel, notes + from * 6, count);
}
