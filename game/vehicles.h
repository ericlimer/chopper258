
// ( Phase 5: the per-mission setup is data now -- each mission's "setup"
//   effects in data/missions/. What every mission shares stays here, in the
//   original order: the d10 is drawn for every mission (and practice), used or
//   not, because it is the run's second rng_world draw. )
void MissionSet()
{
    step = 0;
    mission_roll = world_random (10);
    cruise->alive = false;
    cruise->xv = 0;

    if (cur_mission)
    {
        MissionCtx cx = { 0 };
        effects_run(&cur_mission->setup, &cx);
    }
}

// ( Phase 1: the pause overlay. Freezes the sim -- the loop calls no delay()/
//   udelay(), so the virtual clock does not advance while paused and mission
//   timing (CalcTime/CalcDif) is unperturbed. It busy-waits on keypressed()
//   exactly like Roster() does, so record/replay stay aligned by call ordinal.
//   Reachable from Input(), Input2() and ManCheck() via Esc. )
static void DrawPauseMenu(int16_t sel)
{
    setfillstyle (1,0);            // ( solid, background ink )
    bar (96,72,224,128);
    setcolor (3);
    rectangle (96,72,224,128);
    setcolor (2);
    outtextxy (140,80,"PAUSED");
    outtextxy (112,98,  sel == 0 ? "> RESUME"       : "  RESUME");
    outtextxy (112,110, sel == 1 ? "> ABORT SORTIE" : "  ABORT SORTIE");
}

void Pause()
{
    int16_t sel = 0;               // ( 0 = Resume, 1 = Abort Sortie )
    bool redraw = true;
    bool running = true;

    screen_save();                 // ( keep the mid-mission frame to resume onto )

    while (running)
    {
        if (redraw) { DrawPauseMenu(sel); redraw = false; }
        if (keypressed())
        {
            switch (readkey())
            {
                case '8': case 72: sel = sel ^ 1; redraw = true; break; // ( up )
                case '2': case 80: sel = sel ^ 1; redraw = true; break; // ( down )
                case 13:                                                // ( Enter )
                    if (sel == 0) running = false;                      // ( Resume )
                    else                                                // ( Abort == destruction )
                    {
                        screen_restore();
                        status = -7;
                        if (eject == 0) Crash();  // ( canonical in-flight loss )
                        man.cond = 0;             // ( pilot lost with the sortie )
                        quit = true;              // ( out through MissionResults )
                        return;
                    }
                    break;
                case 27: running = false; break;                        // ( Esc = Resume )
            }
        }
        else idle_yield();         // ( spare the CPU; the sim clock stays frozen )
    }

    screen_restore();
}

void DrawEnemy()
{
    graphcolormode();

    draw (1,3,9,3,3);
    draw (1,3,1,2,3);
    draw (9,3,9,2,3);
    draw (3,1,1,3,3);
    draw (3,1,4,1,3);
    draw (9,2,7,1,3);
    draw (7,1,6,1,3);
    draw (6,1,6,0,3);
    draw (4,1,4,0,3);
    draw (6,0,4,0,3);

    fillshape (4,2,3,3);
    getpic (enemy,1,0,9,3);
    setcolor (3);  // draw tank
    line (55,51,51,55);
    line (56,51,60,55);
    line (55,53,56,53);
    line (52,54,59,54);
    line (52,56,59,56);
    plot (53,55,3);
    plot (55,55,3);
    plot (57,55,3);
    plot (59,55,3);
    getpic (tankpic1,51,51,60,56);
    draw (53,55,59,55,0);
    plot (52,55,3);
    plot (54,55,3);
    plot (56,55,3);
    plot (58,55,3);
    getpic (tankpic2,51,51,60,56);
    getpic (tankblank,151,51,160,56);
} 

void DrawHeli()
{
    graphcolormode();
    draw (11,10,19,10,3);
    draw (15,11,13,12,3);
    draw (15,11,19,13,3);
    draw (16,14,19,13,3);
    draw (16,14,13,13,3);
    draw (13,13,10,13,3);
    plot (10,12,3);
    draw (17,10,19,10,0);

    getpic (heli,10,10,19,15);
    draw (11,10,19,10,0);
    draw (15,10,19,10,3);
    getpic (tHeli,10,10,19,15);
    draw (11,10,19,10,2);
    getpic (enemyhelipic,10,10,19,15);
    getpic (blank,30,30,39,35);
 
    plot (108,100,3);
    draw (102,101,108,101,3);
    draw (100,102,108,102,3);
    draw (102,103,108,103,3);
    plot (109,102,2);
    getpic (cruisepic1,100,100,109,103);
    draw (109,101,109,103,2);
    plot (110,102,2);
    plot (111,102,2);
    getpic (cruisepic2,100,100,111,103);
    getpic (cruiseblank,150,150,161,153);
}

void DrawHeli2()
{
    graphcolormode();
    draw (19,10,11,10,3);
    draw (15,11,17,12,3);
    draw (15,11,11,13,3);
    draw (14,14,11,13,3);
    draw (14,14,17,13,3);
    draw (17,13,20,13,3);
    plot (20,12,3);
    draw (17,10,19,10,0);
    getpic (heli2,11,10,20,15);


    draw (11,10,19,10,0);
    draw (15,10,19,10,3);
    getpic (tHeli2,11,10,20,15);
    draw (11,10,19,10,2);
    getpic (enemyheli2pic,11,10,20,15);
    setcolor (3);
    line (112,101,115,101);
    line (110,102,115,102);
    plot (19,2,3);
    line (103,104,119,104);
    line (101,105,119,105);
    line (100,106,119,106);
    line (101,107,118,107);
    line (107,108,115,108);
    line (110,109,115,109);
    line (112,110,115,110);
    line (114,111,115,110);
    line (118,103,119,103);

    getimage (101,100,119,110,plane);
    getimage (121,120,139,130,bplane);
}
