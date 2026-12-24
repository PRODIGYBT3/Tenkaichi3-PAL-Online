/* PAL port v30: the series menu's state as the game shows it (src/battle/btl_series.c, Series_Show writes this order). */
#ifndef PORT_SERIES_H
#define PORT_SERIES_H
enum {
    SERIES_ON, SERIES_FT, SERIES_WINS0, SERIES_WINS1, SERIES_FIGHTS, SERIES_LAST, SERIES_CHOICE0, SERIES_CHOICE1, SERIES_CURSOR0, SERIES_CURSOR1,
    SERIES_FRAMES, SERIES_LEAD0, SERIES_LEAD1, SERIES_OVER, SERIES_LEAVING, SERIES_HOLD,
    SERIES_LEFT, SERIES_TIME, /* (v43) the steps left to answer (-1: not counted), and all of them (20 seconds) */
    SERIES_COUNT0, SERIES_COUNT1, SERIES_TEAM0, SERIES_TEAM1 = SERIES_TEAM0 + 3, /* (v49) how many a side has, and who they are (three each) */
    SERIES_N = SERIES_TEAM1 + 3
};
#ifdef __cplusplus
extern "C"
#endif
int Port_SeriesView(int *v);
#endif
