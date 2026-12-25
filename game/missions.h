
void ExtraPoints (int16_t *score,
        double *damage,
        bool tank,
        Buildingtype building,
        Deadhelitype deheli)
{
    int16_t loop;

    for (loop = 1; loop <= NumofBuildings; ++loop)
    {
        if (building[loop] == false)
        {
            switch (loop) {
                case 1 : {
                             dec_by(score,25);
                             break;
                         }
                case 2 : {
                             inc_by(score,5); // ( tower )
                             *damage = *damage + 1;
                             break;
                         }
                case 3 : {
                             inc_by(score,7);   // ( e i building )
                             *damage = *damage + 2.2;
                             break;
                         }
                case 4 : {
                             inc_by(score,9); // ( radar )
                             *damage = *damage + 2;
                             break;
                         }
                case 5 : {
                             inc_by(score,7);
                             *damage = *damage + 2.5;
                             break;
                         }
                case 6 : {
                             inc_by(score,13); // ( radar building )
                             *damage = *damage + 6;
                             break;
                         }
                case 7 : {
                             inc_by(score,10);  // ( ICBM building )
                             *damage = *damage + 7;
                             break;
                         }
                case 8 : {
                             inc_by(score,7);
                             *damage = *damage + 2;
                             break;
                         }
                case 9 : { // ( tower )
                             inc_by(score,5);
                             *damage = *damage + 1;
                             break;
                         }
                case 10 : dec_by(score,25); break; // ( base )
                case 11 : dec_by(score,15); break; // ( good gun )
                case 12 : {    // ( gun )
                              inc_by(score,5);
                              *damage = *damage + 0.5;
                          }

                          break;
            } // ( of case )
        }
    }

    for (loop = 1; loop <= 10; ++loop) 
    {
        if (deheli[loop]) 
        {
            inc_by(score,5);
            *damage = *damage + 1.9;
        }
    }

    if (tank == false) 
    {
        *damage = *damage + 2;
        inc_by(score,3);
    }

}

static void MissionResultText (int16_t x, int16_t y, const char *s) { outtextxy (x,y,s); }

// ( General(), hate == -2: the base blew up and Washington wants a culprit.
//   Phase 5: who gets blamed is the mission's "office" data. The verdict below
//   once sat behind `mis >= 4 || mis <= 13`, which is always true: every
//   mission gets it, and missions with a scapegoat print theirs over it, before
//   or after. Takes the text routine so --mission-selftest can read it. )
static void GeneralBaseLost (const Mission *m, stattype status, MissionTextFn outtext)
{
    outtext (65,35," Back in Washington they are");
    outtext (65,43,"investigating the incident.");
    delay (1500);
    outtext (65,51,"The conclusion has been reached:");

    if ((m) && (m->blame_first))
        for (int k = 0; k < m->nblame; k++) outtext (65, (int16_t) m->blame[k].y, m->blame[k].text);
    outtext (65,59," They believe that you intention-");
    outtext (65,67," ally destroyed the base and killed");
    outtext (65,75," 32 people. You will be put in the");
    outtext (65,83," chair.  Good bye.");
    pstrcpy(status, "dead");
    if ((m) && !(m->blame_first))
        for (int k = 0; k < m->nblame; k++) outtext (65, (int16_t) m->blame[k].y, m->blame[k].text);
}

void General (int16_t hate, const Mission *m, stattype status)
{
    int16_t time_;
    cleardevice();
    setcolor(0);
    setfillstyle(1,3);
    bar (50,20,285,114);
    settextstyle(2,0,5);
    outtextxy (60,20,"IN THE OFFICE :");
    setcolor(2);
    settextstyle (2,0,4);

    time_ = world_random(65);

    switch (hate) {
        case -3 : outtextxy (65,37,"  . . ."); break;
        case -2 : GeneralBaseLost (m, status, MissionResultText); break; // ( base blown up )
        case -1 : {  // ( dead )
                      if ((time_ < 25) && (time_ >= 0 )) 
                      {
                          outtextxy (65,35,"\"Ah darn, we lost another one.\"");
                          outtextxy (65,43,"\"It's okay, General. Life goes");
                          outtextxy (65,51,"on. For most of us anyways.\"");
                      }
                      if ((time_ < 30) && (time_ >= 25 )) 
                      {
                          outtextxy (65,35,"\"I am sorry to say that your");
                          outtextxy (65,43,"husband has been killed in action.\"");
                          outtextxy (65,51,"\"It's okay, General. He wasn't that");
                          outtextxy (65,59,"good of a husband either. Are you");
                          outtextxy (65,67,"doing anything tonight?\"");
                      }
                      if ((time_ >= 30) && (time_ < 35)) 
                      {
                          outtextxy (65,35,"\"I can't believe that he crashed!\"");
                          outtextxy (65,43,"\"You can't predict things like this");
                          outtextxy (65,51,"General.\"");
                          outtextxy (65,59,"\"I know, but that helicopter cost");
                          outtextxy (65,67,"4 million dollars!\"");
                      }
                      if ((time_ >= 35) && (time_ < 40)) 
                      {
                          outtextxy (65,35,"\"I can't believe that he crashed!\"");
                          outtextxy (65,43,"\"Well General you remember our bet.\"");
                          outtextxy (65,51,"\"I know, here's your 5 bucks.\"");
                      }
                      if ((time_ >= 40) && (time_ < 55)) 
                      {
                          outtextxy (65,35,"\"Sure gonna miss old top gun.\"");
                          outtextxy (65,43,"\"Yeah, you can say that again.\"");
                      }
                      if ((time_ >= 55) && (time_ < 60)) 
                      {
                          outtextxy (65,35,"\"I kind of liked that guy.\"");
                          outtextxy (65,43,"\"Yeh.\"");
                      }
                      if ((time_ >= 60) && (time_ < 65)) 
                      {
                          outtextxy (65,35,"\"Man, that guy owed my $10.\"");
                          outtextxy (65,43,"\"Guess you'll never see");
                          outtextxy (65,51,"that again.\"");
                      }
                      break;
                  }
        case 0 : {  // (* mission complete *)
                     if ((time_ >= 0) && (time_ < 9)) 
                     {
                         outtextxy (65,35,"\"Good work, son!\"");
                         outtextxy (65,43,"\"Why thank you, General.\"");
                         outtextxy (65,51,"\"Tell me son, do you like Cuban");
                         outtextxy (65,59,"cigars?\"");
                     }
                     if ((time_ >= 9) && (time_ < 18)) 
                     {
                         outtextxy (65,35,"\"Good work son!\"");
                         outtextxy (65,43,"\"Thank you, General.\"");
                         outtextxy (65,51,"\"You know, I used to be a pilot");
                         outtextxy (65,59,"like you. Back in 1943 I was...\"");
                     }
                     if ((time_ >= 18) && (time_ < 27)) 
                     {
                         outtextxy (65,35,"\"Good work, pilot!\"");
                         outtextxy (65,43,"\"Thank you, General.\"");
                         outtextxy (65,51,"\"I actually didn't think you");
                         outtextxy (65,59,"could pull it off.\"");
                     }
                     if ((time_ >= 27) && (time_ < 40)) 
                     {
                         outtextxy (65,35,"\"Good work son.");
                         outtextxy (65,43,"You're a regular Top Gun.\"");
                         outtextxy (65,51,"\"Thank you, General.\"");
                     }
                     if ((time_ >= 40) && (time_ < 48)) 
                     {
                         outtextxy (65,35,"\"Well, well, well.");
                         outtextxy (65,43,"You are a great pilot!\"");
                         outtextxy (65,51,"\"Thank you, General.\"");
                     }
                     if ((time_ >= 48) && (time_ < 56)) 
                     {
                         outtextxy (65,35,"\"I never had a doubt that");
                         outtextxy (65,43,"he would come through.\"");
                         outtextxy (65,51,"\"I know, General.\"");
                     }
                     if ((time_ >= 56) && (time_ < 65)) 
                     {
                         outtextxy (65,35,"\"Well you sure lucked");
                         outtextxy (65,43,"out this time_.\"");
                         outtextxy (65,51,"\"No General, I'm good.\"");
                     }
                     break;
                 }
        case 1 : {
                     if (time_ < 30) 
                     {
                         outtextxy (65,35,"\"I expected more from you. Next");
                         outtextxy (65,43,"time DO BETTER!\"");
                         outtextxy (65,51,"\"Sorry, sir.\"");
                     }
                     if (time_ > 29) 
                     {
                         outtextxy (65,35,"\"We both know you can");
                         outtextxy (65,43,"do better than that.\"");
                         outtextxy (65,51,"\"Sorry, sir.\"");
                     }
                 }
                 break;
        case 2 : {
                     outtextxy (65,35,"\"I CAN'T BELIEVE WHAT YOU'VE");
                     outtextxy (65,43,"DONE!! You call yourself an Air");
                     outtextxy (65,51,"Force pilot? Get out of my office!\"");
                 }
                 break;
    } // ( of case )
    delay (1000);
    WaitOn (115,101);
} // ( of general )

void CheckRank(pilottype *pilot)
{
    double aver;
    int16_t miss;
    bool new_;

    new_ = false;
    aver = pilot->totalscore / (double) pilot->totalmissions;
    miss = pilot->totalmissions;

    // with pilot do
    {
        if (pstrcmp(pilot->rank, "Private") == 0) 
        {
            if ((aver > 100) && (miss > 1))
                pstrcpy(pilot->rank, "2nd Liut.");
            if (miss > 3) 
            {
                if (aver > 55) pstrcpy(pilot->rank, "2nd Liut.");
                if ((miss > 6) && (aver > 30)) pstrcpy(pilot->rank, "2nd Liut.");
            }
            if (pstrcmp(pilot->rank, "2nd Liut.") == 0) new_ = true;
        }
        if (pstrcmp(pilot->rank, "2nd Liut.") == 0) 
        {
            if ((aver > 120) && (miss > 2)) pstrcpy(pilot->rank, "1st Liut.");
            if (miss > 4) 
            {
                if (aver > 70) pstrcpy(pilot->rank, "1st Liut.");
                if ((miss > 9) && (aver > 50)) pstrcpy(pilot->rank, "1st Liut.");
            }
            if (pstrcmp(pilot->rank, "1st Liut.") == 0) new_ = true;
        }
        if (pstrcmp(pilot->rank, "1st Liut.") == 0) 
        {
            if ((aver > 130) && (miss > 3)) pstrcpy(pilot->rank, "Captain");
            if (miss > 6) 
                if (aver > 80) pstrcpy(pilot->rank, "Captain");
            if (miss > 10) 
                if (aver > 60) pstrcpy(pilot->rank, "Captain");
            if (pstrcmp(pilot->rank, "Captain") == 0) new_ = true;
        }
        if (pstrcmp(pilot->rank, "Captain") == 0) 
        {
            if ((aver > 140) && (miss > 4)) pstrcpy(pilot->rank, "Major");
            if (miss > 7) 
                if (aver > 95) pstrcpy(pilot->rank, "Major");
            if (miss > 11) 
                if (aver > 65) pstrcpy(pilot->rank, "Major");
            if (pstrcmp(pilot->rank, "Major") == 0) new_ = true;
        }
        if (pstrcmp(pilot->rank, "Major") == 0) 
        {
            if ((aver > 150) && (miss > 5)) pstrcpy(pilot->rank, "Colonel");
            if (miss > 8) 
                if (aver > 105) pstrcpy(pilot->rank, "Colonel");
            if (miss > 12) 
                if (aver > 75) pstrcpy(pilot->rank, "Colonel");
            if (pstrcmp(pilot->rank, "Colonel") == 0) new_ = true;
        }
        if (pstrcmp(pilot->rank, "Colonel") == 0) 
        {
            if ((aver > 150) && (miss > 6)) pstrcpy(pilot->rank, "Commando");
            if (miss > 9) 
                if (aver > 110) pstrcpy(pilot->rank, "Commando");
            if (miss > 13) 
                if (aver > 80) pstrcpy(pilot->rank, "Commando");
            if (pstrcmp(pilot->rank, "Commando") == 0) new_ = true;
        }
        if (pstrcmp(pilot->rank, "Commando") == 0) 
        {
            if ((aver > 250) && (miss > 7)) pstrcpy(pilot->rank, "General");
            if (miss > 10) 
                if (aver > 180) pstrcpy(pilot->rank, "General");
            if (miss > 15) 
                if (aver > 100) pstrcpy(pilot->rank, "General");
            if (pstrcmp(pilot->rank, "General") == 0) 
            {
                new_ = true;
                if (pstrcmp(pilot->status, "alive") == 0)
                        pstrcpy(pilot->status, "retired");
            }
        }
    } // { of with }
    if (new_) 
    {
        cleardevice();
        setcolor(0);
        setfillstyle(1,3);
        bar (50,20,300,100);
        settextstyle(2,0,5);
        outtextxy (60,20,"CONGRATULATIONS :");
        setcolor(2);
        settextstyle (2,0,4);
        outtextxy (65,35," You have been promoted to the rank of:");
        if ((aver > 140) && (miss < 4)) 
        {
                char buf[256]; snprintf(buf, 256, "%s%s", pilot->rank + 1, ", for high mission scores.");
                outtextxy (66,44,buf);
        }
        else
            if ((miss > 5) && (aver < 100))
            {
                char buf[256]; snprintf(buf, 256, "%s%s", pilot->rank + 1, ", for completing many missions.");
                outtextxy (66,44,buf);
            }
        else
        {
            char buf[256]; snprintf(buf, 256, "%s%s", pilot->rank + 1, ", for overall performance.");
            outtextxy (70,44,buf);
        }

        if ((pstrcmp(pilot->status, "alive") == 0) && (pstrcmp(pilot->rank, "General") != 0)) outtextxy (65,53,"  Keep up the good work!");
        if (pstrcmp(pilot->rank, "General") == 0)
            outtextxy (65,62,"PS,go past the mountains! (east of NorthCape)");
        WaitOn (115,80);
    }
}

void StatsScreen(pilottype *pilot,
                 int16_t score, int16_t hittotal,
                 double damage,
                 double time_)
{
    char ftime[256];
    char damge[256];
    char x[256];
    char dummy[256];

    setgraphmode (3);
    setbkcolor (0);
    settextstyle (2,0,6);
    setcolor (2);
    outtextxy (10,10,"Mission Stats");
    setcolor (3);
    rectangle (5,5,280,195);
    settextstyle (2,0,4);
    outtextxy (30,25,"mission score ");
    int2str (score,dummy);
    outtextxyp(200,25,dummy);
    outtextxy (30,35,"time in flight (sec.)");
    real2str (time_,4,2,ftime);
    outtextxyp(200,35,ftime);
    outtextxy (30,45,"damage on enemy (mil.)");

    sprintf(damge, " $%4.1f", damage);
    outtextxyp(200,45,damge);
    outtextxy (30,55,"status ");
    outtextxyp(200,55,pilot->status);
    outtextxy (30,65,"hits taken");
    int2str(hittotal,dummy);
    outtextxyp(200,65,dummy);
    setcolor (2);
    settextstyle (2,0,6);

    // with pilot do
    {
        pilot->dmg = pilot->dmg + damage;
        outtextxy (10,100,"Life Time Stats");
        setcolor (3);
        settextstyle (2,0,4);
        outtextxy(30,115,"total missions");
        int2str (pilot->totalmissions,x);
        outtextxyp(200,115,x);
        outtextxy (30,125,"total score ");
        int2str(pilot->totalscore,x);
        outtextxyp(200,125,x);
        outtextxy (30,135,"average score ");
        real2str((double) pilot->totalscore / pilot->totalmissions, 4, 2, x);
        outtextxyp(200,135,x);
        outtextxy (30,145,"rank ");
        outtextxyp(200,145,pilot->rank);
        outtextxy (30,155,"total damage in (mil.)");

        sprintf(damge, " $%4.1f", pilot->dmg);   // ( was this mission's damage again )
        outtextxyp(200,155,damge);
    }

    WaitOn (95,180);
}

// ( The verdict: the mission's own outcome rules, unless the base you'd land
//   at is gone. Takes the text routine so --mission-selftest can read it. )
static void MissionVerdict (struct pilottype *pilot, const Mission *m, int16_t onscreen,
                            double timedif, int16_t cond, int16_t *score, int16_t *hate,
                            MissionTextFn outtext)
{
    // ( Phase 8: in a campaign, a base that was rubble at take-off doesn't void it )
    if (CampaignBaseVerdict(onscreen)) // ( Phase 9: a later map asks after the base it left )
    {
        MissionResult r;
        mission_outcome (m, pilot->rank, timedif, &r, outtext);
        *score = r.score;
        *hate = r.hate;
        if (r.pilot_status) pstrcpy(pilot->status, r.pilot_status);
    }
    else {
        *score = 0;
        outtext (65,35," The base has been destroyed.");
        outtext (65,43,"Nobody is left from the explosion.");
        if (cond > 0) 
        {
            outtext (65,51,"Everyone is dead except you.");
            *hate = -2;
        }
        if (cond <= 0) *hate = -3;
    }
}

// ( Phase 5: the 20-case switch is each mission's "outcomes" rules in
//   data/missions/ (game/mission_game.h runs them). Retired with `level` (F-1):
//   the 0.8 / 1.1 / 1.3 score multiplier and the level-scaled eject penalty. )
void MissionResults(struct pilottype *pilot,
                     const Mission *m,
                     int16_t onscreen,
                     double timedif,
                     int16_t cond,
                     double damage,
                     int16_t hittotal)
{
    int16_t hate; // ( 0 to 3 (how mad the general is) )
    int16_t score;
    char dummy[64];

    setgraphmode(1);
    cleardevice();
    setcolor(0);
    setfillstyle(1,3);
    bar (50,20,285,180);
    settextstyle(2,0,5);
    outtextxy (60,20,"MISSION  RESULTS :");
    setcolor(2);
    settextstyle (2,0,4);
    MissionVerdict (pilot,m,onscreen,timedif,cond,&score,&hate,MissionResultText);
    mission_hate = hate; // ( Phase 7: the campaign pays on it )

    ExtraPoints (&score,&damage,tank->alive,building,deheli);

    (void)(hate);
    if ((score < 0)) score = score / 3;

    outtextxy (75,130,"MISSION SCORE :");
    sprintf(dummy, " %d", score);
    outtextxyp(175,130,dummy);
    pilot->totalscore = pilot->totalscore + score;
    delay (500);
    WaitOn (115,157);
    General (hate,m,pilot->status); // ( conversation in his office )

    if ((cond < 1)) 
    {
        if ((onscreen < 7) || (onscreen > 8)) pstrcpy(pilot->status, "dead");
        else pstrcpy(pilot->status, "missing");
    }
    CheckRank (pilot);
    StatsScreen (pilot,score,hittotal,damage,timedif);
    setgraphmode (0);
} //    { of mission results }


