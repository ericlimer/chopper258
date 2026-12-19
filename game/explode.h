
void dostatus();
void dostatus2();
void CheckBuildings();

void HeliDestroyed(Entity *eh);

void BlowUp(double xx, double yy, int16_t ssize)
{
    Entity *eh;
    for (looop = 1; looop <= ssize; ++looop)
    {
        if (sounds > 0) sound (60-looop);
        circle (round_ (xx),round_ (yy),looop,2);
        circle (round_ (xx+5),round_ (yy+4),looop,3);
        circle (round_ (xx+5),round_ (yy-4),looop,2);

        udelay(looop * 500);
    }
    nosound();
    for (looop = 1; looop <= ssize; ++looop)
    {
        if (sounds > 0) sound (65-looop);
        circle (round_ (xx),round_ (yy),looop,0);
        circle (round_ (xx+5),round_ (yy+4),looop,0);
        circle (round_ (xx+5),round_ (yy-4),looop,0);

        udelay(looop * 250);
    }
    nosound();
    RememberHole (round_ (xx-ssize), round_ (yy-ssize-4), round_ (xx+ssize+5), round_ (yy+ssize+4),
                  CRATER_BLAST, round_ (xx), round_ (yy), ssize);
    if ((x-5 < xx+ssize) && (x+15 > xx-ssize) && (y-5 < yy+ssize) && (y+10 > yy-ssize)) status = 0;
    if ((x-10 < xx+ssize) && (x+20 > xx-ssize) && (y-10 < yy+ssize) && (y+15 > yy-ssize)) 
    {
        status = status -2;
        fall = fall + 0.15;
        dostatus();
    }
    if ((cruise->x-15 < xx+ssize) && (cruise->x+30 > xx-ssize) && (cruise->y-15<yy+ssize)&&(cruise->y+30>yy-ssize) &&
            (cruise->alive)) CruiseCrash();
    if ((pl->x-15 < xx+ssize) && (pl->x+30 > xx-ssize) && (pl->y-15<yy+ssize)&&(pl->y+30>yy-ssize) &&
            (pl->alive)) 
    {
        pl->hp = pl->hp - 2;
        pl->fall = pl->fall + 0.75;
        pl->engine = pl->engine / 3.0;
        if ((pl->hp < 1)) PlCrash();
    }
    FOR_HELIS(eh)
    if ((eh->x-15 < xx+ssize) && (eh->x+30 > xx-ssize) && (eh->y-15<yy+ssize)&&(eh->y+30>yy-ssize) &&
            (eh->alive)) 
        HeliDestroyed(eh);
    if ((man.x-5 < xx+ssize) && (man.x+15 > xx-ssize) && (man.y-5 < yy+ssize) && (man.y+10 > yy-ssize)) man.cond = 0;
    if ((man.x-15 < xx+ssize) && (man.x+30 > xx-ssize) && (man.y-15<yy+ssize) && (man.y+30>yy-ssize)) 
        man.cond=man.cond-1;
    if ((man.x-10 < xx+ssize) && (man.x+20 > xx-ssize) && (man.y-10 < yy+ssize) && (man.y+15 > yy-ssize)) 
    {
        man.cond = man.cond -1;
        fall = fall + 0.25;
        dostatus2();
    }
    for (loop = 1; loop <= totalmen; loop++)
        if ((SOLD(loop).x-10 < xx+ssize) && (SOLD(loop).x+20 > xx-ssize) && (SOLD(loop).y-10 < yy+ssize)
                && (SOLD(loop).y+15>yy-ssize)) 
            if ((SOLD(loop).screen == onscreen) && (SOLD(loop).hp > 0)) 
            {
                SOLD(loop).hp = 0;
                setfillstyle (1,0);
                bar (round_(SOLD(loop).x-5),round_(SOLD(loop).y-10),round_(SOLD(loop).x+5),round_(SOLD(loop).y+1));
                setfillstyle (1,1);
                DeleteMan (loop);
            }
    EntitiesBlast (xx,yy,ssize); // ( Phase 4: data kinds in the blast )
    CheckBuildings();
}

void Fire(double Xdes,double Ydes,double Xtarget,double Ytarget)
{
    if (bombtotal < MaxBomb) 
    {
        inc(&bombtotal);
        bomb[bombtotal].x = Xdes;
        bomb[bombtotal].y = Ydes;
        bomb[bombtotal].xv = (Xtarget-Xdes) / 7.5;
        bomb[bombtotal].yv = (Ytarget-Ydes) / 10 -3;
        bomb[bombtotal].power = 5;
        bomb[bombtotal].kind = 0;
    }
} // ( of fire )
