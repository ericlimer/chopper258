#pragma once
//
// THE ORACLE: verbatim copies of the mission code Phase 5 deleted (issue #7).
//
// Nothing in the game calls this. game/mission_selftest.h (--mission-selftest)
// runs these copies and the data-driven replacements on the same state and
// demands identical results: every mission, every d10 roll of its setup, and a
// large sweep of end-of-mission states through its outcome rules. The goldens
// only fly three missions; this is what proves the other seventeen.
//
// The bodies are pasted unchanged from game/vehicles.h, game/missions.h,
// game/chopper2.c and game/title.h at the commit before the migration. The only
// edits are the function wrappers, outtextxy() routed to a recorder, and score /
// hate starting at the value the new evaluator gives a result no rule matches
// (the original left them uninitialised). Don't "fix" anything in here.
//

// ( MissionSet(), game/vehicles.h )
static void legacy_MissionSet(int16_t mis)
{
    int16_t rand2;

    step = 0;
    rand2 = world_random (10);
    cruise->alive = false;
    cruise->xv = 0;

    if (mis == 3) {
        eheli[1] = true;
        eheli[2] = true;
        enemyheli->alive = true;
        enemyheli->x = 1500;
        enemyheli->y = 50;
        enemyheli->xv = 0;
        enemyheli->yv = 0;
        curreheli = 1;
        enemyheli->tag = 1;
    }

  if (mis == 9 || mis == 10 || mis == 12 || mis == 13)
      step = 5;

  if (mis == 7)
  {
     eheli[1] = true;
     eheli[3] = true;
  }
  if (mis == 1)
    eheli[2] = true;
  if (mis == 4)
      if (rand2 < 5) scene = "night";
  if (mis == 2)
  {
      if (rand2 < 4) scene = "night";
      cruise->alive = true;
      cruise->x = 3200;
      cruise->y = 50;
      cruise->xv = -4;
      cruise->yv = -1;
  }

  if (mis == 6 || mis == 8)
    if (rand2 < 6) scene = "night";

  if ((mis == 11) && (rand2 < 4)) step = 5;

  if (mis == 14)
  {
      if (rand2 == 4) scene = "night";
      pl->alive = true;
      pl->x = 3000;
  }

  if (mis == 15)
  {
      step = 5;
      if (rand2 < 4) scene = "night";
      pl->alive = true;
  }

  if (mis == 16)
  {
      eheli[1] = true;
      eheli[2] = true;
      enemyheli->alive = true;
      enemyheli->x = -600;
      enemyheli->y = 50;
      enemyheli->xv = 0;
      enemyheli->yv = 0;
      curreheli = 1;
      enemyheli->tag = 1;
      pl->alive = true;
      pl->x = 3000;
      if (rand2 < 4) scene = "night";
  }

  if (mis == 17)
  {
      if (rand2 < 4) scene = "night";
      cruise->alive = true;
      cruise->x = -1700;
      cruise->y = 50;
      cruise->xv = -4;
      cruise->yv = -1;
      step = 5;
  }

  if (mis == 18)
  {
      cruise->alive = true;
      cruise->x = 2000;
      cruise->y = 50;
      cruise->xv = -3;
      cruise->yv = -1;
  }

  if (mis == 19)
  {
      pl->alive = true;
      pl->x = 2800;
      step = 4;
  }

  if (mis == 20)
  {
      eheli[1] = true;
      enemyheli->alive = true;
      enemyheli->x = 600;
      enemyheli->y = 50;
      enemyheli->xv = 0;
      enemyheli->yv = 0;
      cruise->alive = true;
      cruise->x = 2000;
      cruise->y = 50;
      cruise->xv = -5;
      cruise->yv = -1;
      curreheli = 1;
      enemyheli->tag = 1;
      pl->alive = true;
      pl->x = 5000;
      if (rand2 < 4) scene = "night";
  }


}


// ( MissionResults(), game/missions.h: the per-mission switch and its guard,
//   which picks score, hate and the text. The rest of MissionResults stays
//   generic C. )
#define outtextxy(x_, y_, s_) legacy_text((x_), (y_), (s_))
static void legacy_results(struct pilottype *pilot, int16_t onscreen, double timedif,
                           int16_t cond, int16_t mis, Buildingtype building, Deadhelitype deheli,
                           bool cruisealive, bool tank, bool pl, int16_t cruisexv, int16_t step,
                           int16_t *score_out, int16_t *hate_out)
{
    int16_t hate = 2;
    int16_t score = 0;
    int16_t loop;
    int16_t counter;
    if (((building[1]) && (onscreen < 9)) || ((building[10]) && (onscreen > 9))) 
        switch (mis) {
            case 1 : {
                         if ((cond > 0) && (timedif <= 60) && (deheli[1])) 
                         {
                             outtextxy (65,35," You destroyed the \"P-77\" helicopter");
                             outtextxy (65,43,"in less than 1 minute. Good job!");
                             outtextxy (65,51,"The General would like to congratulate");
                             outtextxy (65,59,"you.");
                             score = 75;
                             hate = 0;
                         }
                         if ((cond > 0) && (timedif > 60) && (deheli[1])) 
                         {
                             outtextxy (65,35," You destroyed the \"P-77\" helicopter.");
                             outtextxy (65,43,"But not in 1 minute! Our forces were");
                             outtextxy (65,51,"massively delayed! The General wants ");
                             outtextxy (65,59,"to see you in his office!");
                             hate = 1;
                             score = 45;
                         }
                         if ((deheli[1] == false) && (cond > 0)) 
                         {
                             outtextxy (65,35,"   The \"P-77\" helicopter was not");
                             outtextxy (65,43,"destroyed! Next time do your mission");
                             outtextxy (65,51,"before returning home! The General");
                             outtextxy (65,59,"wants to see you in his office!");
                             hate = 2;
                             score = 0;
                         }
                         if ((deheli[1] == false) && (cond < 1)) 
                         {
                             outtextxy (65,35,"   The \"P-77\" helicopter was not");
                             outtextxy (65,43,"destroyed and you were tragically");
                             outtextxy (65,51,"kill in action. You will be");
                             outtextxy (65,69,"remembered.");
                             hate = -1;
                             score = onscreen;
                         }
                         if ((deheli[1]) && (cond < 1)) 
                         {
                             outtextxy (65,35," The \"P-77\" helicopter was destroyed");
                             outtextxy (65,43,"but you were tragically killed in");
                             outtextxy (65,51,"action. You will be remembered.");
                             hate = -1;
                             score = 40;
                         }
                     }  // ( mis 1 )
                     break;
            case 2 : {
                         if ((building[1] == false) || (cond < 1) || (cruisealive) || (cruisexv == -32)) 
                         {
                             outtextxy (65,35," You failed in completing your");
                             outtextxy (65,43,"mission.");
                             if ((cruisealive)) 
                                 outtextxy (65,51,"The missile wasn't destroyed.");
                             else if ((cond < 1)) outtextxy (65,51, "You & the missile were destroyed.");
                             hate = 2;
                             score = 2;
                             if (building[1] == false) hate = -2;
                             if (cond < 1) hate = -3;
                         }
                         else
                         {
                             outtextxy (65,35," You destroyed the cruise missile");
                             outtextxy (65,43,"and returned safely. Good Job.");
                             hate = 0;
                             score = 100;
                         }
                     }  // ( mis 2 )
                     break;
            case 3 : {
                         if ((cond > 0) && (deheli[1])) 
                         {
                             outtextxy (65,35," You destroyed the \"P-79\" helicopter.");
                             outtextxy (65,43,"Good job!  You are ready for more.");
                             outtextxy (65,51,"The General would like to congratulate");
                             outtextxy (65,59,"you.");
                             score = 50;
                             hate = 0;
                         }
                         if ((deheli[1] == false) && (cond > 0)) 
                         {
                             outtextxy (65,35,"   The \"P-79\" helicopter was not");
                             outtextxy (65,43,"destroyed! Next time do your mission");
                             outtextxy (65,51,"before returning home! The General");
                             outtextxy (65,59,"wants to see you in his office!");
                             hate = 2;
                             score = 1;
                         }
                         if ((deheli[1] == false) && (cond < 1)) 
                         {
                             outtextxy (65,35,"   The \"P-79\" helicopter was not");
                             outtextxy (65,43,"destroyed and you were tragically");
                             outtextxy (65,51,"killed in action. You will be");
                             outtextxy (65,59,"remembered.");
                             hate = -1;
                             score = 2;
                         }
                         if ((deheli[1]) && (cond < 1)) 
                         {
                             outtextxy (65,35," The \"P-79\" helicopter was destroyed");
                             outtextxy (65,43,"but you were tragically killed in");
                             outtextxy (65,51,"action. You will be remembered.");
                             hate = -1;
                             score = 35;
                         }
                     }  // ( mis 3 )
                     break;
            case 4 : {
                         if ((cond > 0) && (building[3] == false)) 
                         {
                             outtextxy (65,35," You destroyed the E. I. building.");
                             outtextxy (65,43,"Kuremee has been killed. Good job.");
                             outtextxy (65,51,"The General would like to congratulate");
                             outtextxy (65,59,"you.");
                             score = 60;
                             hate = 0;
                         }
                         if ((building[3]) && (cond > 0)) 
                         {
                             outtextxy (65,35,"   The Kuremee was not killed!");
                             outtextxy (65,43,"Next time do your mission before");
                             outtextxy (65,51,"returning home! The General wants");
                             outtextxy (65,59,"to see you in his office! Now!");
                             hate = 2;
                             score = 1;
                         }
                         if ((building[3] == false) && (cond < 1)) 
                         {
                             outtextxy (65,35,"   The E. I. Building was destroyed.");
                             outtextxy (65,43,"Kuremee was creamed, but so were you.");
                             outtextxy (65,51,"You will be remembered.");
                             hate = -1;
                             score = 45;
                         }
                         if ((building[3]) && (cond < 1)) 
                         {
                             outtextxy (65,35,"The E.I. Building was not destroyed,");
                             outtextxy (65,43,"and you were tragically killed in");
                             outtextxy (65,51,"action. You will be remembered.");
                             hate = -1;
                             score = 2;
                         }
                     }  //  ( mis 4 )
                     break;
            case 5 : {
                         if ((cond > 0) && (building[4] == false)) 
                         {
                             outtextxy (65,35," You destroyed the radar. It will");
                             outtextxy (65,43,"take at least 7 days for them to");
                             outtextxy (65,51,"replace it. Now we can initiate");
                             outtextxy (65,59,"our surprise attack. Good work!");
                             score = 70;
                             hate = 0;
                         }
                         if ((building[4]) && (cond > 0)) 
                         {
                             outtextxy (65,35,"   The radar wasn't destroyed!");
                             outtextxy (65,43,"Always do your mission before");
                             outtextxy (65,51,"returning home. I guess we'll have");
                             outtextxy (65,59,"to get a real pilot to do the job.");
                             outtextxy (65,67,"The General would like to say some-");
                             outtextxy (65,75,"thing to you. He's in his office.");
                             hate = 2;
                             score = 1;
                         }
                         if ((building[4] == false) && (cond < 1)) 
                         {
                             outtextxy (65,35,"   The radar was destroyed but you");
                             outtextxy (65,43,"were tragically killed. You will be");
                             outtextxy (65,51,"remembered.");
                             hate = -1;
                             score = 45;
                         }
                         if ((building[4]) && (cond < 1)) 
                         {
                             outtextxy (65,35," The radar was not destroyed,");
                             outtextxy (65,43,"and you were tragically killed in");
                             outtextxy (65,51,"action. You will be remembered.");
                             hate = -1;
                             score = 2;
                         }
                     }  //  ( mis 5 )
                     break;
            case 6 : {
                         if ((cond > 0) && (step == 2)) 
                         {
                             outtextxy (65,35," You transferred the top secret");
                             outtextxy (65,43,"device within two minutes and");
                             outtextxy (65,51,"returned safely. Good work!");
                             score = 105;
                             hate = 0;
                         }
                         if ((cond > 0) && (step == 1)) 
                         {
                             outtextxy (65,35," You transferred the top secret");
                             outtextxy (65,43,"device. But not in two minutes!");
                             outtextxy (65,51,"The timing was critical, and");
                             outtextxy (65,59,"you messed up!");
                             score = 65;
                             hate = 1;
                         }
                         if ((step == 0) && (cond > 0)) 
                         {
                             outtextxy (65,35,"   The device wasn't transferred!");
                             outtextxy (65,43,"Next time do your mission before");
                             outtextxy (65,51,"returning home. I guess we'll have");
                             outtextxy (65,59,"to get a real pilot to do the job.");
                             outtextxy (65,67,"The General wants you in his");
                             outtextxy (65,75,"office, pronto!");
                             hate = 2;
                             score = 0;
                         }
                         if ((step > 0) && (cond < 1)) 
                         {
                             outtextxy (65,35,"   The device was sent, but you");
                             outtextxy (65,43,"were tragically killed. You will");
                             outtextxy (65,51,"be remembered for your valor.");
                             hate = -1;
                             score = 55;
                         }
                         if ((step == 0) && (cond < 1)) 
                         {
                             outtextxy (65,35," You were killed before getting");
                             outtextxy (65,43,"a chance to transfer the secret");
                             outtextxy (65,51,"device. You will be remembered.");
                             hate = -1;
                             score = 2;
                         }
                     }  //  ( mis 6 )
                     break;
            case 7 : {
                         if ((cond > 0) && (onscreen == 15)) 
                         {
                             outtextxy (65,35,"You transferred the top secret");
                             outtextxy (65,43,"papers successfully. Good job.");
                             score = 65;
                             hate = 0;
                         }
                         if ((onscreen == 3) && (cond > 0)) 
                         {
                             outtextxy (65,35,"  The papers weren't transferred!");
                             outtextxy (65,43,"Next time do your mission before");
                             outtextxy (65,51,"returning home. I guess we'll have");
                             outtextxy (65,59,"to get a REAL pilot to do the job.");
                             outtextxy (65,67,"The General wants you in his");
                             outtextxy (65,75,"office right now!");
                             hate = 2;
                             score = 0;
                         }
                         if ((cond < 1)) 
                         {
                             outtextxy (65,35,"   The papers weren't sent and you");
                             outtextxy (65,43,"were tragically killed. You will be");
                             outtextxy (65,51,"remembered.");
                             hate = -1;
                             score = 1;
                         }
                     }  //  ( mis 7 )
                     break;
            case 8 : {
                         if ((cond > 0) && (step == 1) && (onscreen == 15)) 
                         {
                             outtextxy (65,35," You picked up the top secret");
                             outtextxy (65,43,"capsule and returned it to");
                             outtextxy (65,51,"NorthCape Base. The General");
                             outtextxy (65,59,"is very pleased.");
                             if ((pstreq(pilot->rank, "Private")) || (pstreq(pilot->rank,"2nd Liut.")) || (pstreq(pilot->rank,  "1st Liut."))) 
                                 outtextxy (65,67,"This could mean a promotion.");
                             score = 130;
                             hate = 0;
                         }
                         if ((cond > 0) && (step == 1) && (onscreen == 3)) 
                         {
                             outtextxy (65,35," You picked up the top secret");
                             outtextxy (65,43,"capsule but, you returned it");
                             outtextxy (65,51,"to the wrong base! You were");
                             outtextxy (65,59,"supposed to return it to");
                             outtextxy (65,67,"NorthCape Base.");
                             score = 133;
                             hate = 1;
                         }
                         if ((step == 0) && (cond > 0)) 
                         {
                             outtextxy (65,35,"   The capsule wasn't retrieved!");
                             outtextxy (65,43,"Next time do your mission before");
                             outtextxy (65,51,"returning home. I guess will have");
                             outtextxy (65,59,"to get some other pilot to do the");
                             outtextxy (65,67,"job. The General wants you in his");
                             outtextxy (65,75,"office.");
                             hate = 2;
                             score = 0;
                         }
                         if ((step == 1) && (cond < 1)) 
                         {
                             outtextxy (65,35," The capsule was retrieved but you");
                             outtextxy (65,43,"were tragically killed. You will");
                             outtextxy (65,51,"be remembered for your courage.");
                             hate = -1;
                             score = 75;
                         }
                         if ((step == 0) && (cond < 1)) 
                         {
                             outtextxy (65,35," You were killed before getting");
                             outtextxy (65,43,"a chance to retrieve the secret");
                             outtextxy (65,51,"capsule. You will be remebered.");
                             hate = -1;
                             score = 3;
                         }
                     }  //  ( mis 8 )
                     break;
            case 9 : {
                         if ((cond > 0) && (building[9] == false)) 
                         {
                             outtextxy (65,35," You destroyed the tower.");
                             outtextxy (65,43,"Now we can initiate our");
                             outtextxy (65,51,"attack on the enemy terr-");
                             outtextxy (65,59,"itory. Good job.");
                             score = 35;
                             hate = 0;
                         }
                         if ((cond > 0) && (building[9])) 
                             {
                              outtextxy (65,35," You didn't do your mission!");
                              outtextxy (65,43,"You were supposed to destroy");
                              outtextxy (65,51,"the tower!  Now we can't");
                              outtextxy (65,59,"attack the enemy territory");
                              outtextxy (65,67,"because the tower is guarding");
                              outtextxy (65,75,"it.");
                              score = 1;
                              hate = 1;
                              }
                              if ((cond < 1) && (building[9]))
                             {
                                 outtextxy (65,35,"   The tower wasn't destroyed.");
                                 outtextxy (65,43,"You were killed in action. You");
                                 outtextxy (65,51,"will be remembered.");
                                 hate = -1;
                                 score = 1;
                             }
                         if ((cond < 1) && (building[9] == false)) 
                         {
                             outtextxy (65,35," The tower was destroyed but so");
                             outtextxy (65,43,"were you. You will be remembered.");
                             hate = -1;
                             score = 20;
                         }
                     }  //  ( mis 9 )
                     break;
            case 10 : {
                          if ((cond > 0) && (building[8] == false)) 
                          {
                              outtextxy (65,35," You destroyed the lab.");
                              outtextxy (65,43,"No more worry of that");
                              outtextxy (65,51,"weapon now.  Good job.");
                              score = 40;
                              hate = 0;
                          }
                          if ((cond > 0) && (building[8]))
                                  {
                                  outtextxy (65,35," You didn't do your mission!");
                                  outtextxy (65,43,"You were supposed to destroy");
                                  outtextxy (65,51,"the lab!  They might you the");
                                  outtextxy (65,59,"the weapon on us now!  Hope-");
                                  outtextxy (65,67,"fully you.");
                                  score = 1;
                                  hate = 1;
                                  }
                                  if ((cond < 1) && (building[8])) 
                                  {
                                  outtextxy (65,35,"   The lab wasn't destroyed.");
                                  outtextxy (65,43,"You were killed in action. You");
                                  outtextxy (65,51,"will be remembered.");
                                  hate = -1;
                                  score = 1;
                                  }
                                  if ((cond < 1) && (building[8] == false))
                          {
                              outtextxy (65,35," The lab was destroyed but so");
                              outtextxy (65,43,"were you. You will be remembered.");
                              hate = -1;
                              score = 25;
                          }
                      }  //  ( mis 10 )
                      break;
            case 11 : {
                          counter = 0;
                          for (loop = 2; loop <= NumofBuildings; loop++)
                              if (building[loop] == false) inc(&counter);
                          if (building[11] == false) dec(&counter);
                          if ((cond > 0) && (counter == 9)) 
                          {
                              outtextxy (65,35," All of the enemy buildings");
                              outtextxy (65,43,"have been destroyed. It will");
                              outtextxy (65,51,"take them at least a year for");
                              outtextxy (65,59,"them to recover. You are a");
                              outtextxy (65,67,"true Commando. Great work.");
                              score = 160;
                              hate = 0;
                          }
                          if ((cond > 0) && (in(counter,6,8))) 
                          {
                              outtextxy (65,35," You destroyed most of the");
                              outtextxy (65,43,"buildings, but not all of");
                              outtextxy (65,51,"them. The enemy is working");
                              outtextxy (65,59,"on repair. We might get some");
                              outtextxy (65,67,"attacks because the enemy");
                              outtextxy (65,75,"wasn't totally destroyed.");
                              score = 90;
                              hate = 1;
                          }
                          if ((cond > 0) && (in(counter,1,5))) 
                          {
                              outtextxy (65,35," You did not complete your");
                              outtextxy (65,43,"mission. The General isn't");
                              outtextxy (65,51,"pleased.");
                              score = 30;
                              hate = 1;
                          }
                          if ((cond < 1) && (in(counter,1,5)))
                          {
                              outtextxy (65,35,"   You destroyed some buildings,");
                              outtextxy (65,43,"but you are unfortunately apart");
                              outtextxy (65,51,"of the rubble. You will be remem-");
                              outtextxy (65,59,"bered for your effort.");
                              hate = -1;
                              score = 50;
                          }
                          if ((cond < 1) && (counter < 3)) 
                          {
                              outtextxy (65,35,"   You were killed before");
                              outtextxy (65,43,"completing your mission.");
                              outtextxy (65,51,"You will be remembered for");
                              outtextxy (65,59,"your bravery.");
                              hate = -1;
                              score = 5;
                          }
                          if ((cond < 1) && (in(counter,6,8))) 
                          {
                              outtextxy (65,35,"   You destroyed most of the build-");
                              outtextxy (65,43,"ings, but you were killed in action.");
                              outtextxy (65,51,"You will be remembered for your skill.");
                              hate = -1;
                              score = 80;
                          }
                          if ((cond < 1) && (counter == 9)) 
                          {
                              outtextxy (65,35,"   You destroyed all of the buildings,");
                              outtextxy (65,43,"but you were tragically killed in");
                              outtextxy (65,51,"action. You will be remembered for your");
                              outtextxy (65,59,"great skill.");
                              hate = -1;
                              score = 140;
                          }
                          if ((cond > 0) && (counter == 0)) 
                          {
                              outtextxy (65,35," You failed to destroy any buildings.");
                              outtextxy (65,43,"Do your mission before returning home!");
                              hate = 2;
                              score = 1;
                          }
                      }  //  ( mis 11 )
                      break;
            case 12 : {
                          if ((cond > 0) && (building[9] == false)) 
                          {
                              outtextxy (65,35," You destroyed the enemy guard tower");
                              outtextxy (65,43,"and returned home alive. Good Job!");
                              outtextxy (65,51,"The General would like to congratulate");
                              outtextxy (65,59,"you.");
                              score = 45;
                              hate = 0;
                          }
                          if ((building[9]) && (cond > 0)) 
                          {
                              outtextxy (65,35,"   The tower wasn't destroyed!");
                              outtextxy (65,43,"Next time do your mission before");
                              outtextxy (65,51,"returning home! I guess we'll have");
                              outtextxy (65,59,"to get REAL pilot to do the job.");
                              hate = 2;
                              score = 1;
                          }
                          if ((building[9] == false) && (cond < 1)) 
                              {
                               outtextxy (65,35,"   The tower was destroyed, but you");
                               outtextxy (65,43,"were taken out too. Good try. You");
                               outtextxy (65,51,"will be remembered for trying.");
                               hate = -1;
                               score = 25;
                               }
                              if ((building[9]) && (cond < 1)) 
                              {
                                  outtextxy (65,35," The tower was not destroyed,");
                                  outtextxy (65,43,"and you were tragically killed in");
                                  outtextxy (65,51,"action. You will be remembered.");
                                  hate = -1;
                                  score = 2;
                              }
                      }  //  ( mis 12 )
                      break;
            case 13 : {
                          if ((cond > 0) && (tank == false)) 
                          {
                              outtextxy (65,35," You destroyed the enemy tank and");
                              outtextxy (65,43,"returned home alive. Good Job! The");
                              outtextxy (65,51,"General would like to congratulate");
                              outtextxy (65,59,"you.");
                              score = 65;
                              hate = 0;
                          }
                          if ((tank) && (cond > 0)) 
                          {
                              outtextxy (65,35,"   The Tank wasn't destroyed!");
                              outtextxy (65,43,"Next time do your mission before");
                              outtextxy (65,51,"returning home! I guess we'll have");
                              outtextxy (65,59,"to get REAL pilot to do the job.");
                              hate = 2;
                              score = 0;
                          }
                          if ((tank == false) && (cond < 1)) 
                          {
                              outtextxy (65,35,"   The tank was destroyed, but so");
                              outtextxy (65,43,"were you.  You will be remembered.");
                              hate = -1;
                              score = 30;
                          }
                          if ((tank) && (cond < 1)) 
                          {
                              outtextxy (65,35," The tank was not destroyed,");
                              outtextxy (65,43,"and you were tragically killed in");
                              outtextxy (65,51,"action.");
                              hate = -1;
                              score = 1;
                          }
                      }  //  ( mis 13 )
                      break;
            case 15 : {
                          if ((cond > 0) && (pl == false)) 
                          {
                              if (building[1]) 
                              {
                                  outtextxy (65,35," You destroyed the enemy transport");
                                  outtextxy (65,43,"plane returned home alive. The");
                                  outtextxy (65,51,"General is very happy about it.");
                                  if ((pstreq(pilot->rank, "Private")) || (pstreq(pilot->rank, "2nd Liut.")) || (pstreq(pilot->rank, "1st Liut."))) 
                                      outtextxy (65,67,"This could mean a promotion.");
                                  score = 115;
                                  hate = 0;
                              }
                              else
                              {
                                  outtextxy (65,35," You destroyed the enemy transport");
                                  outtextxy (65,43,"plane and returned home alive. But");
                                  outtextxy (65,51,"Ocale Base was destroyed.");
                                  score = 35;
                                  hate = 1;
                              }
                          }
                          if ((pl) && (cond > 0)) 
                          {
                              outtextxy (65,35,"   The plane wasn't destroyed.");
                              outtextxy (65,43,"Next time do your mission before");
                              outtextxy (65,51,"returning home. I guess we'll have");
                              outtextxy (65,59,"to get a better pilot next time.");
                              hate = 2;
                              score = 5;
                          }
                          if ((pl == false) && (cond < 1)) 
                          {
                              outtextxy (65,35,"   The plane was destroyed, but so");
                              outtextxy (65,43,"were you. You will be remembered.");
                              hate = -1;
                              score = 50;
                          }
                          if ((pl) && (cond < 1)) 
                          {
                              outtextxy (65,35," The plane was not destroyed,");
                              outtextxy (65,43,"and you were tragically killed in");
                              outtextxy (65,51,"action.");
                              hate = -1;
                              score = 5;
                          }
                      }  //  ( mis 15 )
                      break;
            case 14 : {
                          if ((cond > 0) && (pl == false)) 
                          {
                              if (building[1]) 
                              {
                                  outtextxy (65,35," You destroyed the enemy transport");
                                  outtextxy (65,43,"plane and returned home alive. The");
                                  outtextxy (65,51,"General is very happy about it.");
                                  score = 90;
                                  hate = 0;
                              }
                              else
                              {
                                  outtextxy (65,35," You destroyed the enemy transport");
                                  outtextxy (65,43,"plane and returned home alive. But");
                                  outtextxy (65,51,"Ocale Base was destroyed.");
                                  score = 35;
                                  hate = 1;
                              }
                          }
                          if ((pl) && (cond > 0)) 
                          {
                              outtextxy (65,35,"   The plane wasn't destroyed.");
                              outtextxy (65,43,"Next time do your mission before");
                              outtextxy (65,51,"returning home. I guess we'll have");
                              outtextxy (65,59,"to get a better pilot next time.");
                              hate = 2;
                              score = 5;
                          }
                          if ((pl == false) && (cond < 1)) 
                          {
                              outtextxy (65,35,"   The plane was destroyed, but so");
                              outtextxy (65,43,"were you. You will be remembered.");
                              hate = -1;
                              score = 45;
                          }
                          if ((pl) && (cond < 1)) 
                          {
                              outtextxy (65,35," The plane was not destroyed,");
                              outtextxy (65,43,"and you were tragically killed in");
                              outtextxy (65,51,"action.");
                              hate = -1;
                              score = 5;
                          }
                      }  //  ( mis 14 )
                      break;
            case 16 : {
                          if (building[1] == false)
                          {
                              outtextxy (65,35,"  Ocale base was destroyed.");
                              outtextxy (65,43,"  You have failed.");
                              hate = 2;
                              score = 2;
                          }
                          else // ( building[1] == true )
                          {
                              hate = 1;
                              if (pl == false)
                              {
                                  outtextxy (65,35,"The enemy plane was destroyed,");
                                  if ((deheli[1])) 
                                      outtextxy (65,43,"and so was the enemy helicopter.");
                                  else
                                      outtextxy (65,43,"but not the enemy helicopter.");
                              }
                              else // ( if pl is false )
                              {
                                  outtextxy (65,35,"The enemy plane was not destroyed,");
                                  if ((deheli[1])) 
                                      outtextxy (65,43,"but the enemy helicopter was.");
                                  else
                                      outtextxy (65,43,"and neither was the enemy helicopter.");
                              }
                              if (pl == false) score = 65;
                              else score = 0;
                              if ((deheli[1])) inc_by(&score,25);
                              if ((cond > 0) && (score > 25))
                                  inc_by(&score,40);
                                      else 
                                      if (cond < 1) hate = -1;
                                      else
                                      {
                                      hate = 2;
                                      outtextxy (65,51,"Do the mission before returning home!");
                                      }
                                      if (cond < 1) outtextxy (65,51,"  You were killed in action.");
                                      if (score == 130) 
                                      {
                                      outtextxy (65,51,"  Good work.");
                                      hate = 0;
                                      }
                                      } // ( else )
                                      }  //  ( mis 16 )
                                      break;
                                      case 17 : {
                                      if (building[1] == false)
                                      {
                                      outtextxy (65,35,"  Ocale base was destroyed.");
                                      outtextxy (65,43,"  You have failed.");
                                      hate = 2;
                                      score = 2;
                                      }
                                      else // ( building[1] == true )
                                      {
                                          if (cruisealive == false) 
                                          {
                                              outtextxy (65,35," You destroyed the cruise missile");
                                              score = 150;
                                              hate = 0;
                                              if (cond > 0) outtextxy (65,43," and returned safely. Good Job.");
                                              else
                                              {
                                                  outtextxy (65,43," but were killed in action.");
                                                  score = 40;
                                                  hate = -1;
                                              }
                                          }
                                          else // ( cruisealive == true )
                                          {
                                              if (cond > 0) 
                                              {
                                                  outtextxy (65,35," You didn't finish your mission!!");
                                                  outtextxy (65,43," You were supposed to destroy the");
                                                  outtextxy (65,51," cruise missile, it will be here");
                                                  outtextxy (65,59," any time now.");
                                                  hate = 2;
                                                  score = 0;
                                              }
                                              else
                                              {
                                                  outtextxy (65,35," You didn't destroy the cruise");
                                                  outtextxy (65,43,"missile and were killed. You will");
                                                  outtextxy (65,51,"be remembered.");
                                                  score = 2;
                                                  hate = -1;
                                              }
                                          }
                                      }
                                                }//  ( mis 17 )
                                                break;
                                      case 18 : {
                                                    if (building[1] == false)
                                                    {
                                                        outtextxy (65,35,"  Ocale Base was destroyed.");
                                                        outtextxy (65,43,"  You have failed.");
                                                        hate = 2;
                                                        score = 2;
                                                    }
                                                    else // ( building[1] == true )
                                                    {
                                                        if (cruisealive == false) 
                                                        {
                                                            outtextxy (65,35," You destroyed the cruise missile");
                                                            score = 150;
                                                            hate = 0;
                                                            if (cond > 0) 
                                                            {
                                                                outtextxy (65,43," and returned home safely.");
                                                                if (step == 0) outtextxy (65,51," Great Job!");
                                                                if (step == 1) 
                                                                {
                                                                    outtextxy (65,51," Though the explosion of the");
                                                                    outtextxy (65,59," missile was far enough away");
                                                                    outtextxy (65,67," from our base, your chopper");
                                                                    outtextxy (65,75," wasn't. You are contaminated.");
                                                                    score = score - 35;
                                                                    pstrcpy(pilot->status, "C");
                                                                }
                                                                if (step == 2) 
                                                                {
                                                                    outtextxy (65,51," The explosion of the missile");
                                                                    outtextxy (65,59," wasn't far enough away from");
                                                                    outtextxy (65,67," our base. You and the rest of");
                                                                    outtextxy (65,75," us are contaminated.");
                                                                    pstrcpy(pilot->status, "C");
                                                                    hate = -3;
                                                                }
                                                            }
                                                            else
                                                            {
                                                                outtextxy (65,43," but were killed in action.");
                                                                score = 40;
                                                                hate = -1;
                                                            }
                                                        }
                                                        else // ( cruisealive == true )
                                                        {
                                                            if (cond > 0) 
                                                            {
                                                                outtextxy (65,35," You didn't finish your mission!!");
                                                                outtextxy (65,43," You were supposed to destroy the");
                                                                outtextxy (65,51," cruise missile, it will be here");
                                                                outtextxy (65,59," any time now.");
                                                                hate = 2;
                                                                score = 0;
                                                            }
                                                            else
                                                            {
                                                                outtextxy (65,35," You didn't destroy the cruise");
                                                                outtextxy (65,43,"missle and were killed. You will");
                                                                outtextxy (65,51,"be remembered.");
                                                                score = 2;
                                                                hate = -1;
                                                            }
                                                        }
                                                    }
                                                }//  ( mis 18 )
                                                break;
                                      case 19 : {
                                                    if (building[1] == false)
                                                    {
                                                        outtextxy (65,35,"  Ocale Base was destroyed.");
                                                        outtextxy (65,43,"  You have failed.");
                                                        hate = 2;
                                                        score = 2;
                                                    }
                                                    else // ( building[1] == true )
                                                    {
                                                        if (pl == false)
                                                        {
                                                            outtextxy (65,35," You destroyed the enemy plane,");
                                                            score = 135;
                                                            hate = 0;
                                                            if (cond > 0) 
                                                            {
                                                                outtextxy (65,43," and returned home safely.");
                                                                if (tank == false) 
                                                                {
                                                                    outtextxy (65,51," The 'object' turned out to be");
                                                                    outtextxy (65,59," a tank. It was also destroyed.");
                                                                    outtextxy (65,67," Great Job!");
                                                                    score = score + 15;
                                                                }
                                                                else
                                                                {
                                                                    outtextxy (65,51," The 'object' turned out to be");
                                                                    outtextxy (65,59," a tank. It wasn't destroyed.");
                                                                }
                                                            }
                                                            else // ( cond =< 0 )
                                                            {
                                                                outtextxy (65,43," but were killed in action.");
                                                                score = 40;
                                                                hate = -1;
                                                            }
                                                        }
                                                        else // ( pl == true )
                                                        {
                                                            if (cond > 0) 
                                                            {
                                                                outtextxy (65,35," You didn't finish your mission!!");
                                                                outtextxy (65,43," You were supposed to destroy the");
                                                                outtextxy (65,51," plane! Maybe we can find someone");
                                                                outtextxy (65,59," more qualified.");
                                                                hate = 2;
                                                                score = 1;
                                                            }
                                                            else
                                                            {
                                                                outtextxy (65,35," You didn't destroy the plane");
                                                                outtextxy (65,43," and were killed. You might be");
                                                                outtextxy (65,51," remembered.");
                                                                score = 2;
                                                                hate = -1;
                                                            }
                                                        }
                                                    }
                                                }//  ( mis 19 )
                                                break;
                                      case 20 : {
                                                    if (building[1] == false)
                                                    {
                                                        outtextxy (65,35,"  Ocale Base was destroyed.");
                                                        outtextxy (65,43,"  You have failed.");
                                                        hate = 2;
                                                        score = 2;
                                                    }
                                                    else // ( building[1] == true )
                                                    {
                                                        hate = 1;
                                                        if (cruisealive == false)
                                                        {
                                                            outtextxy (65,35," The cruise missile was destroyed,");
                                                            if ((deheli[1])) 
                                                                outtextxy (65,43," and so was the enemy helicopter.");
                                                            else
                                                                outtextxy (65,43," but not the enemy helicopter.");
                                                        }
                                                        else // ( if pl is false )
                                                        {
                                                            outtextxy (65,35," The cruise missile was not destroyed,");
                                                            if ((deheli[1])) 
                                                                outtextxy (65,43," but the enemy helicopter was.");
                                                            else
                                                                outtextxy (65,43," and neither was the enemy helicopter.");
                                                        }
                                                        if (cruisealive == false) score = 85;
                                                        else score = 0;
                                                        if ((deheli[1])) inc_by(&score,25);
                                                        if ((cond > 0) && (score > 25)) inc_by(&score,20);
                                                        else
                                                            if (cond < 1) hate = -1;
                                                            else
                                                            {
                                                                hate = 2;
                                                                outtextxy (65,51,"Do the mission before returning home!");
                                                            }
                                                        if (cond < 1) outtextxy (65,51," You were killed in action.");
                                                        if (score == 130) 
                                                        {
                                                            outtextxy (65,51," Good work.");
                                                            hate = 0;
                                                        }
                                                    } // ( else )
                                                } // ( mis 20 )
                                                break;
        } // ( of case )
    else {
        score = 0;
        outtextxy (65,35," The base has been destroyed.");
        outtextxy (65,43,"Nobody is left from the explosion.");
        if (cond > 0) 
        {
            outtextxy (65,51,"Everyone is dead except you.");
            hate = -2;
        }
        if (cond <= 0) hate = -3;
    }

    *score_out = score;
    *hate_out = hate;
}

// ( General(), game/missions.h: the hate == -2 case, which read `mis` )
static void legacy_general_base_lost(int16_t mis, stattype status)
{
    switch (-2) {
        case -2 : {  // ( base blown up )
                      outtextxy (65,35," Back in Washington they are");
                      outtextxy (65,43,"investigating the incident.");
                      delay (1500);
                      outtextxy (65,51,"The conclusion has been reached:");

                      if (mis == 1 || mis == 3)
                      {
                          outtextxy (65,59," They believe the enemy heli-");
                          outtextxy (65,67," copter destroyed the base. Your");
                          outtextxy (65,75," name is cleared.");
                      }
                      if (mis >= 4 || mis <= 13)
                      {
                          outtextxy (65,59," They believe that you intention-");
                          outtextxy (65,67," ally destroyed the base and killed");
                          outtextxy (65,75," 32 people. You will be put in the");
                          outtextxy (65,83," chair.  Good bye.");
                          pstrcpy(status, "dead");
                      }
                      if (mis == 2) 
                      {
                          outtextxy (65,59," They believe the cruise missile");
                          outtextxy (65,67," destroyed the base. Your name is");
                          outtextxy (65,75," cleared. Washington is disapointed");
                          outtextxy (65,83," in your performance.");
                      }
                      if (mis > 13) 
                      {
                          outtextxy (65,59," They believe the enemy plane");
                          outtextxy (65,67," bombed the base. Your name is");
                          outtextxy (65,75," cleared. Washington is disapointed");
                          outtextxy (65,83," in your performance.");
                      }

                  }  // ( base blown up )

                  break;
    }
}
#undef outtextxy

// ( Main(), game/chopper2.c: mission 8's capsule, every tick )
static void legacy_capsule_tick(int16_t mis)
{
        if ((onscreen == 11) && (mis == 8)) 
        {
            if ((eject > 0) && (man.x > 49) && (man.x < 54) && (man.y > 170)) 
                if (step == 0)
                {
                    draw (50,174,51,174,0);
                    gotoxy (1,1);
                    step = 1;
                    writeln_str("Capsule Retrieved.       ");
                }
            if ((eject == 0) && (y > 150) && (x > 40) && (x < 60) && (step == 0)) 
                draw (50,174,51,174,2);
        }
}

// ( Doscreen() case 11, game/chopper2.c: the capsule drawn on arrival )
static void legacy_capsule_drawn(int16_t mis)
{
    if (mis == 8)
        if (step == 0) draw (50,174,51,174,2);
}

// ( CruiseCrash(), game/chopper2.c: mission 18's fallout )
static void legacy_cruise_crash(int16_t mis)
{
    if (mis == 18) 
    {
        setbkcolor (15);
        setbkcolor (bkcolor);
        palette (3);
        palette (2);
        if ((cruise->x < x + 70) && (cruise->x > x - 70)) step = 1;
        if ((cruise->x < 700+(3-onscreen)*320)) step = 2;
    }
}

// ( Rearm(), game/chopper2.c: whether the pad asks "Are you returning?", and
//   mission 6's device transfer when it doesn't )
static bool legacy_rearm_prompts(int16_t mis) { return !(onscreen == 15) || !(mis == 6); }
static void legacy_rearm_transfer(void)
{
    if (step == 0)
    {
        gotoxy (1,1);
        step = 1;
        CalcTime();
        if (CalcDif < 120) step = 2;
        writeln_str("Device transferred.    ");
        delay (1500);
    }
}

// ( Mission(), game/title.h: which mission a choice and a d5 roll give )
static int16_t legacy_pick(char dif, int16_t myrand)
{
    int16_t mis_ = 0, *mis = &mis_;
    if (dif == '1') {

        switch (myrand) {
            case 0: *mis = 3; break;
            case 1: *mis = 12; break;
            case 2: *mis = 9; break;
            case 3: *mis = 10; break;
            case 4: *mis = 7; break;
        }
    }
    else if (dif == '2') {
        switch (myrand) {
            case 0: *mis = 1; break;
            case 1: *mis = 4; break;
            case 2: *mis = 5; break;
            case 3: *mis = 13; break;
            case 4: *mis = 14; break;
        }
    }
    else if (dif == '3') {
        switch (myrand) {
            case 0: *mis = 2; break;
            case 1: *mis = 6; break;
            case 2: *mis = 8; break;
            case 3: *mis = 11; break;
            case 4: *mis = 15; break;
        }
    }
    else if (dif == '4') {
        switch (myrand) {
            case 0: *mis = 16; break;
            case 1: *mis = 17; break;
            case 2: *mis = 18; break;
            case 3: *mis = 19; break;
            case 4: *mis = 20; break;
        }
    }

    return mis_;
}

// ( the other mission-id reads: Enemyshoot() `mis == 3`, ResetVars() `mis != 3`,
//   and `level` -- every golden flew '1' (WIMP) )
static bool legacy_helis_strafe_base(int16_t mis) { return mis == 3; }
static bool legacy_keeps_curreheli(int16_t mis) { return mis == 3; }
#define LEGACY_L1_AMMO     150   /* ResetVars2(): level '1' */
#define LEGACY_L1_REARM    150   /* Rearm(): level '1' */
#define LEGACY_L1_EJECT    50    /* BlowUp() after an eject: level '1' */
#define LEGACY_L1_PICKUP   40    /* Main(): autopilot pick-up, level '1' */
#define LEGACY_L1_LVL      1
