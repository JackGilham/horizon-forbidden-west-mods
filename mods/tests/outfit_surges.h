/* Integrated with the Outfit Wheel fixture to exercise the real input,
   HUD and normal-release paths with interleaved combat catalogue data. */
static BYTE reward_data[SURGE_SLOTS][0x50], surge_art[SURGE_SLOTS][0x38];
static BYTE surge_names[SURGE_SLOTS][0x10], rank_data[3][24], effect_level[0x30];
static BYTE language_vt[0xa8], effect_text[0x10];
static char surge_titles[SURGE_SLOTS][32];
static Object rewards[256], requested;
static int ranks[SURGE_SLOTS], requests, rank_reads;
static int test_rank(Object c, Object reward)
{
    assert(c==combat);
    int slot=surge_slot(reward);
    assert(slot>=0);
    ++rank_reads;
    return ranks[slot];
}
void test_surge_request(Object c, Object reward)
{
    assert(c==combat && reward && !session.open && last_action==0);
    requested=reward;
    ++requests;
}
static int test_language(Object languages) { assert(languages==game+0x1feb920); return 1; }

static void check_surge_arrow(int expected)
{
    assert(session.valor);
    check_arrow(expected);
}

static void point_surge(int slot)
{
    Projection view;
    assert(projection(&view) && screen_point(&view,hud.surge_icon[slot],&mouse));
    tick();
    assert(session.focus && session.valor && session.sector==slot);
    check_surge_arrow(surges.items[slot].reward ? slot : -1);
}

static void check_category_memory(void)
{
    Binding keyboard=controls[0].category, pad=controls[1].category;
    controls[0].category=binding("Mouse5",false);
    controls[1].category=binding("DPadDown",true);
    assert(remember_category && !last_valor);
    open_wheel(95,false);
    assert(strstr(label_text[116],"Mouse_XButton2") && strstr(label_text[116],"Valor Surges"));
    press(185); assert(!session.valor);
    press(205); assert(session.valor && strstr(label_text[116],"Outfits"));
    point_surge(5);
    mouse=(Point){960,540}; tick(); assert(!session.focus);
    check_surge_arrow(6);
    close_wheel(6,true);
    assert(last_action==6 && !requests && !live_strings);

    /* Reopening on the other device remembers only the category. */
    int lookups=skill_lookups;
    active_index=7;
    open_ring(96,true);
    assert(session.valor && hud.triple && hud.preview==6 && !outfits.count && skill_lookups==lookups);
    check_surge_arrow(6);
    press(27); assert(session.valor && strstr(label_text[116],"Xbox_Dpad_Down"));
    press(28);
    assert(!session.valor && session.focus && session.sector==-1 && session.allowed);
    assert(outfits.count==8 && outfits.equipped==7 && session.page==1 && !strcmp(last_title,"Outfit 7"));
    check_outfit_arrow(1);
    assert(!hud.triple && !hud.surge_brush[6][0x78] && !hud.surge_portrait[0x78]);
    close_wheel(7,true);
    assert(!last_valor && last_action==0 && !requests && !live_strings);

    active_index=1;
    open_wheel(97,false);
    press(205); close_wheel(7,true);
    open_ring(98,false);
    assert(session.valor && !outfits.count && !strcmp(last_title,"Surge 6 III"));
    /* The equipped pointer can change while weapons retain input. */
    put(combat,0x68,NULL); tick();
    assert(!session.focus && session.sector==-1 && surges.learned==18);
    check_surge_arrow(-1);
    put(combat,0x68,reward_data[6]); tick();
    check_surge_arrow(6);
    close_wheel(6,true);
    assert(last_action==6 && !requests && !live_strings);
    controls[0].category=keyboard;
    controls[1].category=pad;
    remember_category=false;
    assert(last_valor);
    puts("Passed category memory, remapped mouse and controller prompts, and deferred outfit paging.");
}

static void check_display_modes(int key)
{
    int frame=200;
    for (int w=DETAILS_NONE; w<=DETAILS_FULL; ++w)
    for (int s=DETAILS_NONE; s<=DETAILS_FULL; ++s)
    for (int v=0; v<=1; ++v) {
        weave_display=(enum DetailMode)w;
        skill_display=(enum DetailMode)s;
        show_valor_effects=v;
        int lookups=skill_lookups;
        open_wheel(frame++,false);
        check_outfit_arrow(1);
        assert(!strcmp(last_title,"Outfit 1") && hud.diamonds[4][0x78] && hud.portrait[0x78]);
        assert(hud.weaves[0][0x78]==(w!=DETAILS_NONE) && hud.weave_name[0][0x78]==(w==DETAILS_FULL));
        assert(hud.weave_divider[0x78]==(w==DETAILS_FULL) && hud.skill_divider[0x78]==(s!=DETAILS_NONE));
        if (w==DETAILS_ICONS)
            assert(*(float *)(hud.weaves[0]+0xe0)>*(float *)(hud.diamonds[4]+0xe0));
        if (s==DETAILS_NONE) assert(skill_lookups==lookups);
        for (int i=0;i<MAX_SKILLS;++i) {
            assert(hud.skill_name[i][0x78]==(s==DETAILS_FULL));
            assert(hud.skill_icon[i][0x78]==(s!=DETAILS_NONE));
            if (s==DETAILS_ICONS) {
                assert(!hud.details[1].skill[i].name);
                assert(*(float *)(hud.skill_icon[i]+0xe4)==*(float *)(hud.skill_icon[0]+0xe4));
                assert(fabsf(*(float *)(hud.skill_icon[i]+0xe0)+*(float *)(hud.skill_icon[5-i]+0xe0))<0.01f);
            }
        }
        press(key);
        check_surge_arrow(6);
        assert(hud.effects[0x78]==v && hud.skill_divider[0x78]==v);
        assert(!hud.weaves[0][0x78] && !hud.skill_icon[0][0x78] && hud.check[0][0x78]);
        assert(!strcmp(last_title,"Surge 6 III") && !strcmp(last_category,"Hunter"));
        press(key);
        check_outfit_arrow(1);
        assert(!hud.effects[0x78] && hud.skill_divider[0x78]==(s!=DETAILS_NONE));
        assert(hud.weaves[0][0x78]==(w!=DETAILS_NONE) && hud.skill_icon[0][0x78]==(s!=DETAILS_NONE));
        close_wheel(6,true);
        assert(!requests && !live_strings);
    }
    puts("Passed all 18 combinations of weaves, skills and Valor effects across category changes.");
}

static void check_surge_wheel(void)
{
    globals_page(0x1feb920);
    put(game,0x1feb920,language_vt);
    put(language_vt,0xa0,(Object)test_language);
    put(combat,0x30,combat_config);
    put(combat_config,0x70,(Object)rewards);
    *(int *)(combat_config+0x68)=SURGE_SLOTS;
    put(effect_text,0,skill_vt);
    put(effect_text,8,(Object)"Gain <delta>+25%</delta> power.");
    for (int i=0;i<3;++i) put(rank_data[i],8,effect_level);
    for (int i=0;i<SURGE_SLOTS;++i) {
        Object reward=reward_data[i];
        memcpy(reward+8,&surge_ids[i],sizeof(ItemId));
        assert(surge_slot(reward)==i);
        put(reward,0x20,surge_art[i]);
        snprintf(surge_titles[i],sizeof surge_titles[i],"Surge %d",i);
        put(surge_names[i],0,skill_vt);
        put(surge_names[i],8,(Object)surge_titles[i]);
        put(reward,0x28,surge_names[i]);
        put(reward,0x30,effect_text);
        *(int *)(reward+0x38)=3;
        put(reward,0x40,rank_data[0]);
        rewards[(i*5)%SURGE_SLOTS]=reward;
        ranks[i]=3;
    }
    put(combat,0x68,reward_data[6]);
    learned_rank=test_rank;
    int created=node_count, prior=equip_count;
    int key=controls[0].category.code[0];
    assert(key==185);
    check_category_memory();
    check_display_modes(key);
    /* The same head stays lit across this switch. Only the base changes. */
    put(combat,0x68,reward_data[4]);
    open_wheel(99,false); check_outfit_arrow(1);
    press(key); check_surge_arrow(4);
    press(key); check_outfit_arrow(1);
    close_wheel(6,true);
    put(combat,0x68,reward_data[6]);
    open_wheel(101,false);
    assert(!session.valor && hud.switch_hint[0x78] && strstr(label_text[116],"Key_T"));
    point_at(1); press(key);
    assert(session.valor && session.focus && session.sector==-1 && surges.learned==18);
    check_surge_arrow(6);
    assert(hud.triple && ref_at(hud.base[0],0x148)==triple_back);
    assert(hud.check[0][0x78] && hud.check[1][0x78] && !hud.pages[0x78] && !hud.weaves[0][0x78]);
    Object equipped=ref_at(hud.surge_icon[6],0x28);
    assert(fabsf(*(float *)(hud.check[0]+0xe0)-*(float *)(equipped+0x40)-11*wheel_size)<0.001f);
    assert(fabsf(*(float *)(hud.check[0]+0xe4)-*(float *)(equipped+0x44)-19*wheel_size)<0.001f);
    assert(!strcmp(last_title,"Surge 6 III") && !strcmp(last_category,"Hunter"));
    assert(hud.effects[0x78] && strstr(label_text[114],"<em>+25%</em>"));
    int paints=visibility_calls, writes=texture_writes, reads=rank_reads;
    for (int i=0;i<120;++i) tick();
    assert(visibility_calls==paints && texture_writes==writes && rank_reads==reads);
    for (int i=0;i<SURGE_SLOTS;++i) {
        check_icon_centre(hud.surge_icon[i],hud.surge_brush[i],i);
        assert(hud.surge_icon[i][0x78] && ref_at(hud.surge_icon[i],0x148)==surge_art[i]);
        assert(hud.surge_brush[i][0x78] && !memcmp(hud.surge_brush[i]+0x80,tree_color[i/3],16));
        point_surge(i);
        assert(hud.highlight[i/3][0x78] && !strcmp(last_category,trees[i/3]));
        assert(hud.backdrop[0x78] && !memcmp(hud.backdrop+0x80,tree_color[i/3],16));
        assert(ref_at(hud.surge_portrait,0x148)==surge_art[i]);
        assert(hud.effects[0x78] && !requests && equip_count==prior);
    }
    close_wheel(6,true);
    assert(last_action==0 && requests==1 && requested==reward_data[17] && !live_strings);
    open_wheel(102,false);
    assert(hud.backdrop[0x78] && *(float *)(hud.backdrop+0x80)==0.56f);
    for (int i=0;i<SURGE_SLOTS;++i) assert(!hud.surge_brush[i][0x78]);
    assert(!hud.triple && !hud.effects[0x78] && !hud.surge_icon[0][0x78] && hud.icon[0][0x78]);
    check_outfit_arrow(1);
    press(controls[0].page.code[0]); assert(session.page==1);
    press(key); point_surge(2); press(key);
    check_outfit_arrow(-1);
    assert(session.page==1 && session.sector==-1 && !session.valor && hud.pages[0x78]);
    close_wheel(7,true);
    assert(requests==1 && equip_count==prior && last_action==0);

    /* A held stick cannot confirm the newly shown category. */
    open_wheel(103,true); stick[1]=1; press(27);
    assert(session.valor && session.focus && session.sector==-1);
    assert(strstr(label_text[116],"Xbox_Dpad_Up"));
    check_surge_arrow(6);
    stick[1]=0; tick();
    for (int i=0;i<SURGE_SLOTS;++i) {
        float angle=(i-1)*(3.14159265f/9);
        stick[0]=sinf(angle); stick[1]=cosf(angle); tick();
        assert(session.sector==i && requests==1);
        check_surge_arrow(i);
    }
    close_wheel(7,true); assert(last_action==0 && requests==2 && requested==reward_data[17]);
    stick[0]=stick[1]=0;
    open_wheel(104,false); press(key); point_surge(8);
    in_game=false; tick(); in_game=true; tick();
    close_wheel(6,true); assert(requests==2 && last_action==0);
    open_wheel(105,false); press(key); point_surge(7); close_wheel(7,false);
    assert(requests==2 && last_action==0);
    open_wheel(106,false); press(key); point_surge(7); ranks[7]=0; close_wheel(6,true);
    assert(requests==2 && last_action==0);
    locked=true;
    open_wheel(107,false); press(key);
    assert(!session.allowed && !hud.surge_icon[7][0x78] && hud.surge_icon[8][0x78]);
    point_surge(7); assert(!hud.effects[0x78] && !hud.surge_portrait[0x78]);
    assert(!hud.surge_brush[7][0x78] && !hud.backdrop[0x78] && hud.surge_brush[8][0x78]);
    close_wheel(7,true); assert(requests==2 && last_action==0);
    open_wheel(108,false); press(key); sample[0x20+139]=1;
    press(action_keys[2]); assert(session.sector==6); check_surge_arrow(6);
    press(action_keys[2]); assert(session.sector==8); check_surge_arrow(8);
    close_wheel(6,true); assert(requests==3 && requested==reward_data[8] && last_action==0);
    locked=false;
    combat[0x60]=1; put(combat,0x58,reward_data[8]);
    open_wheel(109,false); press(key);
    assert(hud.queued[0x78] && strstr(label_text[115],"Queued") && strstr(label_text[115],"Surge 8"));
    assert(surges.equipped==6 && surges.queued==8);
    check_surge_arrow(6);
    point_surge(2);
    assert(hud.check[0][0x78] && hud.queued[0x78]);
    assert(*(float *)(hud.surge_icon[6]+0x84)==0.5394796f && *(float *)(hud.surge_icon[8]+0x84)==0.74f);
    assert(!memcmp(hud.surge_brush[6]+0x80,hud.surge_brush[8]+0x80,16));
    point_surge(8); close_wheel(6,true); assert(requests==3);
    open_wheel(110,false); press(key); point_surge(6);
    close_wheel(6,true); assert(requests==4 && requested==reward_data[6]);
    open_wheel(111,false); press(key); point_surge(2);
    combat[0x60]=0; put(combat,0x68,reward_data[8]); tick();
    assert(!hud.queued[0x78] && surges.equipped==8 && session.sector==2);
    check_surge_arrow(2);
    mouse=(Point){960,540}; tick(); assert(!session.focus);
    check_surge_arrow(8);
    close_wheel(6,true); assert(requests==4 && last_action==6);
    /* No control replay when opening with the category key held. */
    memset(sample,0,sizeof sample); sample[0x1b8]=1; sample[0x20+key]=1;
    *(uint64_t *)(controller+0x98)=112; tick();
    assert(!session.valor); sample[0x20+key]=0; tick(); press(key);
    assert(session.valor); close_wheel(7,true); assert(requests==4 && last_action==0);
    outfits_enabled=false; stock[8]++;
    int lookups=skill_lookups;
    *(uint64_t *)(controller+0x98)=113; mouse=(Point){960,540}; tick();
    assert(session.valor && !session.focus && !hud.switch_hint[0x78] && lookups==skill_lookups);
    check_surge_arrow(8);
    point_surge(0); close_wheel(6,true); assert(requests==5 && requested==reward_data[0]);
    outfits_enabled=true; stock[8]++;
    memset(ranks,0,sizeof ranks);
    open_wheel(114,false); press(key);
    assert(!surges.learned && !hud.surge_icon[8][0x78] && !hud.check[0][0x78]);
    check_surge_arrow(-1);
    point_surge(8); close_wheel(6,true); assert(requests==5 && last_action==0);
    *(int *)(combat_config+0x68)=257;
    open_wheel(115,false); press(key); assert(!surges.learned && !surges.catalogue);
    close_wheel(7,true);
    assert(node_count==created && !live_strings && equip_count==prior && requests==5);
    puts("Passed 18 surge arrows, mouse/stick targeting, category changes, queue, locks and release isolation.");
}

static void check_surge_rebuild(void)
{
    /* Reuse the same HUD children after a Valor close. A missing triple
       template must leave single-slot art and no stale Valor widgets. */
    *(int *)(combat_config+0x68)=SURGE_SLOTS;
    ranks[8]=3;
    remember_category=true;
    /* Losing just the arrow donor leaves Valor usable and hides reused arrows. */
    open_ring(116,false);
    point_surge(8);
    Object old_arrow=hud.arrow[8];
    close_wheel(6,false);
    put(logic,0x298,NULL); stock[8]++;
    open_ring(117,false);
    assert(session.valor && !hud.arrow[8] && !old_arrow[0x78]);
    press(controls[0].category.code[0]);
    close_wheel(6,false);
    put(logic,0x298,arrow_template); stock[8]++;
    last_valor=true;
    open_ring(119,false);
    assert(old_arrow==hud.arrow[8]);
    point_surge(8);
    Object old_icon=hud.surge_icon[8], old_brush=hud.surge_brush[8], old_hint=hud.switch_hint;
    assert(session.valor && hud.triple && old_icon[0x78] && old_brush[0x78] && old_hint[0x78]);
    close_wheel(6,false);
    put(templates,0,NULL); stock[8]++;
    *(uint64_t *)(controller+0x98)=120; mouse=(Point){960,540}; tick();
    assert(session.open && !hud.has_valor && hud.icon[0][0x78]);
    check_outfit_arrow(1);
    assert(!old_icon[0x78] && !old_brush[0x78] && !old_hint[0x78] && !old_arrow[0x78] && !hud.triple);
    assert(ref_at(hud.base[0],0x148)==frame && ref_at(hud.highlight[0],0x148)==frame);
    press(controls[0].category.code[0]);
    assert(!session.valor && !session.focus);
    close_wheel(6,true); assert(!live_strings);
    put(templates,0,triple); stock[8]++;
    open_ring(121,false);
    assert(session.valor && hud.triple && old_icon[0x78] && old_brush[0x78] && old_hint[0x78]);
    close_wheel(6,true);
    put(templates,0x30,NULL); stock[8]++;
    *(uint64_t *)(controller+0x98)=122; tick();
    assert(!session.open && !live_strings);
}
