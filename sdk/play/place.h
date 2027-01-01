// place.h - a routine in assembler that tools/mkblob.py has made relocatable, put right for the place where it is: behind a
// function of the program ("#pragma behind"), in whose part it is called with desk_call. Its address (plan item 238)
#ifndef PLAY_PLACE_H
#define PLAY_PLACE_H
int desk_call(int address, int a, int b, int c, int d);
#pragma everypart placed

int placed(char *code, const int *rel, int n)
{
    for (int i = 0; i < n; i++)
        *(unsigned *)(code + rel[i] - 1) += (int)code;
    return (int)code;
}
#endif
