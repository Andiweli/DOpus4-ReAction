/*

Directory Opus 4
Original GPL release version 4.12
Copyright 1993-2000 Jonathan Potter

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

All users of Directory Opus 4 (including versions distributed
under the GPL) are entitled to upgrade to the latest version of
Directory Opus version 5 at a reduced price. Please see
http://www.gpsoft.com.au for more information.

The release of Directory Opus 4 under the GPL in NO WAY affects
the existing commercial status of Directory Opus 5.

*/

/*
 * dates.c - date and time text conversion (dopus.library): extended versions of dos.library's
 * DateToStr()/StrToDate() with DOpus's own formats and translated month/day names.
 */

#include "dopuslib.h"
/*
UWORD DayOfWeek (UWORD Year, UWORD Month, UWORD Day)
{
   return (((3 * Year - (7 * (Year + (Month + 9) / 12)) / 4 +
           (23 * Month) / 9 + Day + 2 + 15 -
           ((Year - (Month < 3)) / 100 + 1) * 3 / 4 ) % 7 ));
}
*/

/* DateStamp -> date and time text in the format requested in DT (see struct DOpusDateTime). */
void __saveds DoStampToStr(register struct DOpusDateTime *dt __asm("a0"))
{
    int /*day,mon,yr,*/ hr, min, sec /*,wday,diff*/;
    ULONG /*ds_days,*/ ds_minute, ds_tick;
    char *time;

    time = dt->dat_StrTime;
    dt->dat_StrTime = NULL;
    DateToStr((struct DateTime *)dt);
    dt->dat_StrTime = time;

    if (dt->dat_StrTime) {
        ds_minute = dt->dat_Stamp.ds_Minute;
        ds_tick = dt->dat_Stamp.ds_Tick;

        if (ds_minute > 1440) ds_minute %= 1440;
        if (ds_tick > 3000) ds_tick %= 3000;

        hr = ds_minute / 60;
        min = ds_minute % 60;
        sec = ds_tick / 50;

        if (dt->dat_Flags & DDTF_12HOUR) {
            int ampm;

            if (hr >= 12) {
                if (hr > 12) hr -= 12;
                ampm = 1;
            }
            else {
                if (hr == 0) hr = 12;
                ampm = 0;
            }
            LSprintf(dt->dat_StrTime, "%2ld:%02ld:%02ld%lc", hr, min, sec, (ampm) ? 'P' : 'A');
        }
        else
            LSprintf(dt->dat_StrTime, "%02ld:%02ld:%02ld", hr, min, sec);
    }
    if (dt->dat_StrDate) {
        if (time = strchr(dt->dat_StrDate, ' ')) *time = 0;
    }
}
/*
 * Date and time text -> DateStamp; accepts several formats and "today", "yesterday", weekday names. Returns 1
 * if OK.
 */
int __saveds DoStrToStamp(register struct DOpusDateTime *dt __asm("a0"))
{
    return StrToDate((struct DateTime *)dt);
    /*
    int day,mon,yr,hr,min,sec,a,b,wday,c;
    char *ptr,monstr[20];
    struct DateStamp now;
    char **weekdays=NULL,**shortweekdays=NULL,**special_days=NULL,
        **months=NULL,**shortmonths=NULL;

    if (dt->dat_Flags&DDTF_CUSTOM) {
        weekdays=dt->custom_weekdays;
        shortweekdays=dt->custom_shortweekdays;
        special_days=dt->custom_special_days;
        months=dt->custom_months;
        shortmonths=dt->custom_shortmonths;
    }

    if (!weekdays) weekdays=def_weekdays;
    if (!special_days) special_days=def_special_days;
    if (!months) months=def_months;

    c=0;

    if (dt->dat_StrTime) {
        ptr=getnextbit(dt->dat_StrTime,&hr,0);
        ptr=getnextbit(ptr,&min,0);
        getnextbit(ptr,&sec,0);
        dt->dat_Stamp.ds_Minute=(hr*60)+min;
        dt->dat_Stamp.ds_Tick=sec*50;
        c=1;
    }
    if (dt->dat_StrDate) {
        DateStamp(&now);
        for (a=0;a<7;a++) {
            if (LStrCmpI(dt->dat_StrDate,weekdays[a])==0) break;
            if (shortweekdays) {
                if (LStrnCmpI(dt->dat_StrDate,shortweekdays[a],3)==0) break;
            }
            else if (LStrnCmpI(dt->dat_StrDate,weekdays[a],3)==0) break;
        }
        if (a<7) {
            wday=now.ds_Days%7;
            b=0;
            if (dt->dat_Flags&DDTF_FUTURE) {
                while (wday!=a) {
                    ++wday; ++b;
                    if (wday>6) wday=0;
                };
            }
            else {
                while (wday!=a) {
                    --wday; --b;
                    if (wday<0) wday=6;
                };
            }
            day=now.ds_Days+b;
        }
        else {
            if (LStrCmpI(dt->dat_StrDate,special_days[SPEC_TOMORROW])==0) day=now.ds_Days+1;
            else if (LStrCmpI(dt->dat_StrDate,special_days[SPEC_TODAY])==0) day=now.ds_Days;
            else if (LStrCmpI(dt->dat_StrDate,special_days[SPEC_YESTERDAY])==0) day=now.ds_Days-1;
            else {
                day=1; mon=1; yr=78;
                switch (dt->dat_Format) {
                    case FORMAT_DOS:
                        ptr=getnextbit(dt->dat_StrDate,&day,0);
                        ptr=getnextbit(ptr,(int *)monstr,1);
                        getnextbit(ptr,&yr,0);
                        for (a=0;a<12;a++) {
                            if ((LStrCmpI(monstr,months[a])==0) ||
                                (shortmonths && LStrCmpI(monstr,shortmonths[a])==0) ||
                                (!shortmonths && LStrnCmpI(monstr,months[a],3)==0)) {
                                mon=a+1;
                                break;
                            }
                        }
                        break;

                    case FORMAT_INT:
                        ptr=getnextbit(dt->dat_StrDate,&yr,0);
                        ptr=getnextbit(ptr,&mon,0);
                        getnextbit(ptr,&day,0);
                        break;

                    case FORMAT_USA:
                        ptr=getnextbit(dt->dat_StrDate,&mon,0);
                        ptr=getnextbit(ptr,&day,0);
                        getnextbit(ptr,&yr,0);
                        break;

                    case FORMAT_CDN:
                        ptr=getnextbit(dt->dat_StrDate,&day,0);
                        ptr=getnextbit(ptr,&mon,0);
                        getnextbit(ptr,&yr,0);
                        break;
                }
                if (yr<78) yr+=2000;
                else if (yr<100) yr+=1900;
                if (yr<1978) yr=1978;
                else if (yr>2045) yr=2045;
                --day; --mon;
                for (a=0;a<mon;a++) {
                    day+=mondays[a];
                    if (a==1 && (yr%4)==0 && ((yr%100)!=0 || (yr%400)==0)) ++day;
                }
                for (a=1978;a<yr;a++) {
                    day+=365;
                    if ((a%4)==0 && ((a%100)!=0 || (a%400)==0)) ++day;
                }
            }
        }
        dt->dat_Stamp.ds_Days=day;
        c=1;
    }
    return(c);
*/
}
/* Compare two DateStamps: <0 if DATE is earlier, 0 equal, >0 later. */
int __saveds DoCompareDate(register struct DateStamp *date __asm("a0"), register struct DateStamp *date2 __asm("a1"))
{
    return CompareDates(date2, date);
}
