
// ( #23: Esc used to halt() at every "press space key". After a mission that
//   skipped Save() and CampaignSortieEnded(), so a dead pilot came back alive.
//   Now only the prompts before a mission may quit; the ones after it take Esc
//   as Space, so the results always reach the save. )
static void WaitKey(int16_t x, int16_t y, bool quit_on_esc)
{
    int16_t c; // color
    char keyhit = 'q';

    do {
        // drawn through the layout engine (Phase 1), in whatever ink the last
        // pass left set -- same pixels as the old outtextxy (x-2,y,...)
        {
            const char *prompt = "press space key";
            TextStyle st = { get_font_size(), TEXT_INK_CURRENT, 0, TEXT_LEFT };
            text_box (x-2, y, text_measure (st.font_size, prompt), 0, &st, prompt);
        }
        inc(&c);
        delay (50);

        if (odd (c)) c = 1;
        else c = 2;

        setcolor(c);
        delay (5);
        if (keypressed()) keyhit = readkey();
        if (keyhit == 27) {
            if (quit_on_esc) halt();
            keyhit = ' ';
        }
    } while (keyhit != ' '); // (* 27 = esc *)
}

// before a mission (briefings): Esc quits the game, as it always did
void Wait(int16_t x, int16_t y) { WaitKey(x, y, true); }

// after a mission (results, the General, stats): Esc continues, like Space
void WaitOn(int16_t x, int16_t y) { WaitKey(x, y, false); }

void MissionSetUp()
{
    // draw rect around mission text

    setgraphmode(1);
    cleardevice();
    setcolor(0);
    setfillstyle(1,3);
    bar(50,20,285,150);
    settextstyle(2,0,5);
}

// ( Phase 5: the twenty briefings are data -- each mission's "briefing" in
//   data/missions/, one paragraph wrapped by the text engine (Phase 1) the way
//   Mission 1's already was. The title stays a literal: text_box collapses runs
//   of spaces, and "MISSION  1A" has always had two. )
int16_t MissionBriefing(const Mission *m)
{
    static const TextStyle body = { 4, 2, -8, TEXT_LEFT };
    char title[64];
    int16_t prompt = (int16_t) (m->briefing_bottom - 15);   // ( where Wait() writes "press space key" )

    if (m->briefing_bottom != MISSION_BRIEFING_BOTTOM)
        bar (50,20,285,m->briefing_bottom);                 // ( a taller box; mission 8 had one )
    snprintf (title, sizeof title, "%s :", m->name);
    outtextxy (60,20,title);
    text_box (MISSION_BRIEFING_X, MISSION_BRIEFING_Y, MISSION_BRIEFING_W,
              prompt - 4 - MISSION_BRIEFING_Y, &body, m->briefing);
    return prompt;
}

void Practice()
{
    MissionSetUp();
    outtextxy (60,20," Beginner Practice :");
    setcolor(2);
    settextstyle (2,0,4);
    outtextxy (65,35," Your mission is to fly 3");
    outtextxy (65,43,"screens to the right (3 miles),");
    outtextxy (65,51,"then shoot down the helicopter.");
    outtextxy (65,59,"After that return back to the");
    outtextxy (65,67,"base. Remember to press E to eject");
    outtextxy (65,75,"if things look rough. Good luck!");
    Wait(115,135);
    setgraphmode(0);
}

void Practice1()
{
    MissionSetUp();
    outtextxy (60,20," Mission Results :");
    setcolor(2);
    settextstyle (2,0,4);
    outtextxy (65,35," You completed your beginner");
    outtextxy (65,43,"mission. The General thinks you""re");
    outtextxy (65,51,"ready to do a real one next time.");
    outtextxy (65,59,"Good job.");
    WaitOn(115,135);
    setgraphmode(0);
}

void Practice2()
{
    MissionSetUp();
    outtextxy (60,20," Good Try :");
    setcolor(2);
    settextstyle (2,0,4);
    outtextxy (65,35,"   You unfortunately failed to");
    outtextxy (65,43,"complete your mission. The General");
    outtextxy (65,51,"recommends trying this mission");
    outtextxy (65,59,"again until you can complete it.");
    WaitOn(115,135);
    setgraphmode(0);
}

void Practice3()
{
    MissionSetUp();
    outtextxy (60,20," Bad take off :");
    setcolor(2);
    settextstyle (2,0,4);
    outtextxy (65,35," You need to work on your take-");
    outtextxy (65,43,"offs. Hint- press up once and");
    outtextxy (65,51,"immediately press down twice.");
    outtextxy (65,59,"Then fly out of the hole.");
    WaitOn(115,135);
    setgraphmode(0);
}

