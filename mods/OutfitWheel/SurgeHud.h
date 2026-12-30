#pragma once

static void bind_image(Object image, Object texture)
{
    Object cfg = ref_at(image,0x28);
    if (texture && ref_at(cfg,0xb8) != texture) {
        retain_in(cfg,0xb8,texture);
        set_texture(image,texture);
    }
}

/* The stock single and triple backgrounds share a centre, dimensions,
   orientation and UV flips. Swap their native textures in place. */
static void set_ring_art(bool valor)
{
    if (hud.triple != valor) {
        Object slots = ref_at(hud.config,0x290);
        Object base = ref_at(slots,valor ? 0 : 0x10);
        Object highlight = ref_at(slots,valor ? 0x20 : 0x30);
        for (int i = 0; i < SECTORS; ++i) {
            bind_image(hud.base[i],ref_at(base,0xb8));
            bind_image(hud.highlight[i],ref_at(highlight,0xb8));
        }
        hud.triple = valor;
    }
    if (!hud.has_valor) return;
    hud.preview = -2;
    hud.queue_slot = -2;
    if (valor) {
        paint_detail_icons(-1);
        for (int i = 0; i < SECTORS; ++i) {
            visible(hud.icon[i],false,0);
            visible(hud.rarity[i],false,0);
            visible(hud.fallback[i],false,0);
        }
        visible(hud.pages,false,0);
        move_x(hud.prompt,0);
    }
    for (int i = 0; i < SURGE_SLOTS; ++i) {
        Object reward = valor ? surges.items[i].reward : NULL;
        if (reward) bind_image(hud.surge_icon[i],ref_at(reward,0x20));
        visible(hud.surge_brush[i],reward != NULL,0);
        visible(hud.surge_icon[i],reward != NULL,0);
    }
    visible(hud.check[0],false,0);
    visible(hud.check[1],false,0);
    visible(hud.surge_portrait,false,0);
    visible(hud.queued,false,0);
    visible(hud.effects,false,0);
}

static bool fit_effects(Object actor, SurgeSlot slot)
{
    FooterBounds bounds = footer_bounds();
    float width = bounds.right-bounds.left;
    float room = bounds.bottom-243;
    if (width <= 0 || room <= 0) return false;
    Object level = reward_level(slot.reward,slot.rank);
    struct Details body = {0};
    bool ok = level && collect_details(&body,actor,slot.reward,level);
    if (ok) {
        DetailCell cell = {.name=hud.effects};
        set_font_size(hud.effects,hud.category_font);
        label(hud.effects,body.data);
        measure_cell(&cell,width);
        /* Cap the number of native text layouts even for verbose effects. */
        int low = 1, high = hud.category_font;
        if (cell.height > room || cell.width > width) {
            while (low < high) {
                int font = low+(high-low+1)/2;
                set_font_size(hud.effects,font);
                measure_cell(&cell,width);
                if (cell.height <= room && cell.width <= width) low = font;
                else high = font-1;
            }
            set_font_size(hud.effects,low);
            measure_cell(&cell,width);
        }
        ok = cell.height > 0 && cell.height <= room && cell.width <= width;
        if (ok) place(hud.effects,(bounds.left+bounds.right)/2,243+cell.height/2);
    }
    free(body.data);
    return ok;
}

static void surge_preview(Object actor, int slot)
{
    if (hud.preview == slot) return;
    hud.preview = slot;
    SurgeSlot selected = slot >= 0 ? surges.items[slot] : (SurgeSlot){0};
    show_arrow(selected.reward ? hud.arrow[slot] : NULL,NULL);
    struct Details title = {0};
    const char *text = surges.learned ? "Valor Surges" : "No learned Valor Surges";
    if (slot >= 0) text = "Not learned";
    if (selected.reward) {
        bind_image(hud.surge_portrait,ref_at(selected.reward,0x20));
        if (append_name(&title,selected.reward,selected.rank)) text = title.data;
        else text = "Valor Surge";
    }
    detail_label(hud.title,text,hud.title_font);
    free(title.data);
    visible(hud.title,true,0);
    if (slot >= 0) detail_label(hud.category,trees[slot/PER_TREE],hud.category_font);
    visible(hud.category,slot >= 0,0);
    if (hud.backdrop) {
        if (selected.reward) memcpy(hud.backdrop+0x80,tree_color[slot/PER_TREE],sizeof tree_color[0]);
        visible(hud.backdrop,selected.reward != NULL,0);
    }
    visible(hud.surge_portrait,selected.reward != NULL,0);
    bool effects = show_valor_effects && selected.reward && fit_effects(actor,selected);
    if (hud.skill_divider) visible(hud.skill_divider,effects,0);
    visible(hud.effects,effects,0);
}

static void paint_surges(Object actor, int sector, bool pad, const char *focus)
{
    /* The pointer follows the preview. Only a real selection can equip on release. */
    int slot = sector >= 0 ? sector : surges.equipped;
    for (int i = 0; i < SECTORS; ++i) {
        bool selected = slot >= 0 && i == slot/PER_TREE;
        visible(hud.base[i],!selected,0);
        visible(hud.highlight[i],selected,0);
    }
    for (int i = 0; i < SURGE_SLOTS; ++i) {
        if (!surges.items[i].reward) continue;
        Object icon = hud.surge_icon[i];
        const float white[] = {1,1,1,i == slot ? 1 : 0.78f};
        const float green[] = {0.021219019f,0.5394796f,0.17788844f,1};
        const float amber[] = {1,0.74f,0.19f,1};
        memcpy(icon+0x80,i == surges.equipped ? green : i == surges.queued ? amber : white,16);
        detail_icon_size(icon,i == slot ? 1.22f : 1);
    }
    if (surges.equipped >= 0) {
        float x,y;
        ring_position(surges.equipped,ICON_RADIUS,&x,&y);
        place(hud.check[0],x+11,y+19);
        place(hud.check[1],x+20,y+17);
    }
    visible(hud.check[0],surges.equipped >= 0,0);
    visible(hud.check[1],surges.equipped >= 0,0);
    if (surges.pending && hud.queue_slot != surges.queued) {
        Object languages = game+0x1feb920;
        int (*language)(Object) = (void *)ref_at(ref_at(languages,0),0xa0);
        const char *caption = queue_caption(language(languages));
        struct Details line = {0};
        bool ok = append(&line,caption,strlen(caption)) && append(&line,"  ",2);
        if (ok && surges.queued >= 0) {
            SurgeSlot next = surges.items[surges.queued];
            ok = append_name(&line,next.reward,next.rank);
        } else if (ok) ok = append(&line,"—",3);
        detail_label(hud.queued,ok ? line.data : caption,hud.category_font);
        hud.queue_slot = surges.queued;
        free(line.data);
    }
    visible(hud.queued,surges.pending,0);
    surge_preview(actor,slot);
    bool prompt = pad && controls[1].focus.code[0] >= 0;
    if (prompt) label(hud.prompt,focus);
    visible(hud.prompt,prompt,0);
    visible(hud.root,true,0);
}
