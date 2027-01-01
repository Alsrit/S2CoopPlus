#ifndef S2CP_CONFIG_UI_H
#define S2CP_CONFIG_UI_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool s2cp_config_ui_install(void);
void s2cp_config_ui_shutdown(void);
bool s2cp_config_ui_is_open(void);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_CONFIG_UI_H */
