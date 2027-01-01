/* -*- mode: Pike; c-basic-offset: 3; -*- */

// These set up the mappings of a language class from its arrays with names.

#define SETUPSTUFF                                                      \
      month_n2s=mkmapping(enumerate(12,1,1),month_names);               \
      month_n2ss=                                                       \
         mkmapping(enumerate(12,1,1),map(month_names,predef::`[],0,2)); \
      month_s2n=                                                        \
         mkmapping(map(map(month_names,predef::`[],0,2),flat),  \
                   enumerate(12,1,1))                                   \
         | mkmapping(map(month_names,flat),enumerate(12,1,1));  \
      week_day_n2s= mkmapping(enumerate(7,1,1),week_day_names);         \
      week_day_n2ss= mkmapping(enumerate(7,1,1),                        \
                               map(week_day_names,predef::`[],0,2));    \
      week_day_s2n=                                                     \
         mkmapping(map(map(week_day_names,predef::`[],0,2),flat),       \
                   enumerate(7,1,1))                                    \
         | mkmapping(map(week_day_names,flat),enumerate(7,1,1))

#define SETUPSTUFF2                                                     \
      month_n2s=mkmapping(enumerate(12,1,1),month_names);               \
      month_n2ss=                                                       \
         mkmapping(enumerate(12,1,1),short_month_names);        \
      month_s2n=                                                        \
         mkmapping(map(short_month_names,flat), \
                   enumerate(12,1,1))                                   \
         | mkmapping(map(month_names,flat),enumerate(12,1,1));  \
      week_day_n2s= mkmapping(enumerate(7,1,1),week_day_names);         \
      week_day_n2ss= mkmapping(enumerate(7,1,1),                        \
                               short_week_day_names);   \
      week_day_s2n=                                                     \
         mkmapping(map(short_week_day_names,flat),      \
                   enumerate(7,1,1))                                    \
         | mkmapping(map(week_day_names,flat),enumerate(7,1,1))
