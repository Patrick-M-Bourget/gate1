# Keep host identity stable across releases.
plugkit_add_effect(gate1
    PRODUCT_NAME "gate1"
    COMPANY_NAME "Patrick Bourget"
    BUNDLE_ID "com.pbourget.gate1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Gt01
    UI_MODULE dynamics
    LTO "${GATE1_LTO}"
    STRIP "${GATE1_STRIP}")
