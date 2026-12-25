# Copyright (c) 2025 Salvo Giangreco
# SPDX-License-Identifier: GPL-3.0-or-later

# SEC Floating Feature configuration file for Galaxy S8+ (dream2lte)

# LED Cover
SEC_FLOATING_FEATURE_FRAMEWORK_CONFIG_NFC_LED_COVER_LEVEL=30

# Notification LED
SEC_FLOATING_FEATURE_SETTINGS_SUPPORT_LED_INDICATOR=TRUE

# Device specific
SEC_FLOATING_FEATURE_SETTINGS_CONFIG_BRAND_NAME=Galaxy S8+
SEC_FLOATING_FEATURE_SETTINGS_CONFIG_ELECTRIC_RATED_VALUE=DC 9 V; 1.67 A
SEC_FLOATING_FEATURE_SETTINGS_CONFIG_FCC_ID=SM-G955F

# Charging
# - the S8+ has no USB PD (Super Fast) charging. With this flag Device care turns Adaptive Fast Charging off, so the phone charged slowly
SEC_FLOATING_FEATURE_BATTERY_SUPPORT_PD_HV=
