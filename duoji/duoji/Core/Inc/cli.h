#ifndef CLI_H
#define CLI_H

#ifdef __cplusplus
extern "C" {
#endif

void cli_init(void);
void cli_boot_banner(void);
void cli_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* CLI_H */
