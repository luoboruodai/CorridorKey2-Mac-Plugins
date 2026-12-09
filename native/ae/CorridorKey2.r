#include "AE_EffectVers.h"
#include "EffectIdentity.h"

// Data-fork PiPL. The legacy SDK's standard resource template predates ma64.
#define ATOM(key, length) longint = '8BIM'; longint = key; longint = 0; longint = length;
#define NUMBER(key, value) ATOM(key, 4) longint = value;
#define STRING_ATOM(key, start, end) ATOM(key, (end-start)/8) start: pstring; end: align long;

type 'PiPL' {
    longint = 0; longint = 12;
    NUMBER('kind', 'eFKT')
    STRING_ATOM('name', ns, ne)
    STRING_ATOM('catg', cs, ce)
    STRING_ATOM('ma64', es, ee)
    ATOM('ePVR', 4) integer = 2; integer = 0;
    ATOM('eSVR', 4) integer = PF_PLUG_IN_VERSION; integer = PF_PLUG_IN_SUBVERS;
    NUMBER('eVER', CK_AE_VERSION)
    ATOM('eINF', 2) integer = 0; align long;
    NUMBER('eGLO', CK_AE_FLAGS)
    NUMBER('eGL2', CK_AE_FLAGS2)
    STRING_ATOM('eMNA', ms, me)
    NUMBER('aeFL', 0)
};
resource 'PiPL' (16000) { CK_AE_NAME, CK_AE_CATEGORY, CK_AE_ENTRY, CK_AE_MATCH };
