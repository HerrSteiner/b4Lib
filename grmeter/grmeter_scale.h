/* SPDX-License-Identifier: MIT
   The same calibration is sent to Tk for the scale and used here for the fill. */
#ifndef B4_GRMETER_SCALE_H
#define B4_GRMETER_SCALE_H

enum { GR_SEGMENTS = 40, GR_TICKS = 9 };
static const int gr_db[GR_TICKS] = {0, 3, 6, 12, 18, 24, 36, 60, 100};
static const int gr_row[GR_TICKS] = {0, 6, 12, 18, 24, 28, 32, 36, GR_SEGMENTS};

static int gr_segments(double db)
{
    /* Zero is idle. Light at least one segment for any real attenuation. */
    if (!(db < 0)) return 0;
    double depth = -db;
    for (int i = 1; i < GR_TICKS; ++i) {
        if (depth <= gr_db[i]) {
            double fraction = (depth - gr_db[i-1]) / (gr_db[i] - gr_db[i-1]);
            int row = gr_row[i-1] + (int)(0.5 + fraction * (gr_row[i] - gr_row[i-1]));
            return row > 0 ? row : 1;
        }
    }
    return GR_SEGMENTS;
}
#endif
