#pragma once

/* Direct DamageSettings under the 31 attack animations of the shared player
   spear (18917:0). The 38 nonzero contacts share 29 records. Only three
   animation caps match their direct damage type. Knockaround and Spin_2
   apply LightMelee, so their HeavyMelee caps stay unchanged. */
typedef struct {
    int index, stock;
    enum { HEALTH_L, HEALTH_H, CAP } kind;
    Id id;
} Amount;

static const Id health_light = ID(7a46b30ad8d14ca4,945c8ade3acaccd7);
static const Id health_heavy = ID(fcaeb36295d44bd7,905dece97e30b3a6);
static const Amount shared_light[] = { /* 17220 */
    {   4, 17, HEALTH_L, ID(c3ab58c0f8e54295,9df8b30ef7c28244)},
};
static const Amount spear_hits[] = { /* 18917 */
    {  22, 31, HEALTH_H, ID(3c96e21fde374b69,b57e4698bd919fd2)},
    {  52, 25, HEALTH_H, ID(15a72c56ab504810,b6f2ccefa3299266)},
    { 195, 17, HEALTH_L, ID(05225af38bc04951,9ed03dc697420ba2)},
    { 206, 20, HEALTH_L, ID(07a650307d344eb9,a0c42152aaebcadc)},
    { 232, 43, HEALTH_H, ID(0bb744279e4a4bb6,8e76bbbeb4a437f0)},
    { 258, 24, HEALTH_L, ID(10b3f48974154aa5,a4ea6c1b616de389)},
    { 315, 17, HEALTH_L, ID(1d8a6c72a1af4fe3,af0552864b710663)},
    { 344, 24, HEALTH_L, ID(21d95d72c6a94d77,ae6aa5c8fb73f4bf)},
    { 421, 54, CAP, ID(3182468f69ef4457,8f0a1301f5037757)},
    { 461, 12, HEALTH_L, ID(377296bb7d2f4359,ba9b66b5d6fc9fa5)},
    { 612, 54, HEALTH_H, ID(55713a1cba844237,a0530de5d3b69f30)},
    { 688, 17, HEALTH_L, ID(64ce8c4d344c46b3,a37426682cd4a0a7)},
    { 755, 54, HEALTH_H, ID(74222c6e58b049d1,a54be2e84827f848)},
    { 855, 20, HEALTH_L, ID(8851888425b94eec,a6d886f6e1e9c7f6)},
    { 895, 12, HEALTH_H, ID(91c6de6ba09e448f,ba45f7afe96e1bd3)},
    { 978, 34, HEALTH_H, ID(a2ecfa8bdef34584,ae8aea91f1d704ce)},
    { 991, 26, HEALTH_L, ID(a4d032eb252a4270,9b4dd837da511a8a)},
    {1090, 17, HEALTH_L, ID(b923a51900734f89,a6878c1b986895c7)},
    {1164, 17, HEALTH_L, ID(c702562b49aa411a,9e3b5e5135071051)},
    {1325, 17, HEALTH_L, ID(eb2c5bbd96904dd2,8824d2b7f07a0d7b)},
    {1360, 10, HEALTH_H, ID(f268cb2b761a4407,a0d06f7b2c8ec1a3)},
    {1374, 17, HEALTH_L, ID(f6056f6ca5524701,9e6bcf5d76201b89)},
};
static const Amount combo_hits[] = { /* 19197 */
    {  18,  9, HEALTH_H, ID(5f190401d8194cd7,a3cda08001d449fe)},
    {  40, 34, CAP, ID(1bef0b0a2e2d48b9,8f2cda3309618caf)},
    {  42, 34, HEALTH_H, ID(20e67ccd705d4ffa,bcddb3e6a64d9fdc)},
    {  45, 29, HEALTH_H, ID(27dfbdafbc234266,81237f0c998f0eef)},
    {  66,  9, HEALTH_H, ID(3a8b5a1282d548f4,8e4932ecc6737f1a)},
    { 131, 34, HEALTH_H, ID(890a6596db954e17,8272c2a6b1799148)},
    { 149, 17, HEALTH_L, ID(a41e7ad922314fc6,930fdd6275ec2bc4)},
    { 172, 17, CAP, ID(c7103f99c7e7439d,9bf79f28a2c5a301)},
    { 181, 17, HEALTH_L, ID(d168ca282ebc410c,965463a88573e65a)},
};

static Object base_field(Object setting, const Amount *row)
{
    Object data = setting;
    if (row->kind == CAP) {
        if (!resource(setting,0x18acc38,&row->id) || integer(setting,0x20) != 1 ||
            integer(setting,0x24) < 1 || !(data = ptr(setting,0x28)) ||
            !resource(ptr(data,0),0x18a7420,&health_heavy) || ptr(data,0x10)) return NULL;
        return data + 8; /* DamageClamp.MaxDamage */
    }
    const Id *type = row->kind == HEALTH_L ? &health_light : &health_heavy;
    if (!resource(setting,0x18a8098,&row->id) || !resource(ptr(setting,0x20),0x18a7420,type) ||
        ptr(setting,0x58)) return NULL;
    return setting + 0x50; /* DamageAmount, before perks or hit processing */
}

/* The streaming group is still private. Validate its complete set before
   changing a field. Reprocessing the same group cannot stack the bonus. */
static void scale_group(const Group *group, const Amount *rows, size_t count, enum Notice applied)
{
    Object fields[ARRAYSIZE(spear_hits)];
    if (!count || count > ARRAYSIZE(fields)) return;
    Object first = group->items[rows[0].index];
    if (!resource(first,0x18a8098,&rows[0].id)) return;
    for (size_t i=0; i<count; ++i) {
        const Amount *row = rows+i;
        fields[i] = base_field(group->items[row->index],row);
        if (!fields[i] || (number(fields[i],0) != row->stock &&
                           number(fields[i],0) != row->stock * cfg.multiplier)) {
            notice(BAD_DAMAGE);
            return;
        }
    }
    for (size_t i=0; i<count; ++i) {
        float boosted = rows[i].stock * cfg.multiplier;
        memcpy(fields[i],&boosted,sizeof boosted);
    }
    notice(applied);
}

static void prepare_damage(const Group *group)
{
    switch (group->count) {
        case 54: scale_group(group,shared_light,ARRAYSIZE(shared_light),BASE_LIGHT); break;
        case 217: scale_group(group,combo_hits,ARRAYSIZE(combo_hits),BASE_COMBO); break;
        case 1428: scale_group(group,spear_hits,ARRAYSIZE(spear_hits),BASE_SPEAR); break;
    }
}
