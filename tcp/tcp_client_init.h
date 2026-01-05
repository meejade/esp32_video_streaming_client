/******************************************************************************
 MACROS
 *****************************************************************************/
#ifndef TCP_CLIENT_INIT_H_
#define TCP_CLIENT_INIT_H_

/******************************************************************************
 PUBLIC FUNCTION DECLARATIONS
 *****************************************************************************/
#ifdef __cplusplus
extern "C" {
#endif
esp_err_t tcp_v4_init(void);
esp_err_t tcp_v4_reconnect(void);
#ifdef __cplusplus
}
#endif
// const char *TAG;

#endif 
