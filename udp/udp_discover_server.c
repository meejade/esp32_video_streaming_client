#include "esp_log.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "string.h"

#define BROADCAST_IP "255.255.255.255"
#define PORT 12345

static const char *TAG = "udp_discover";

char* udp_discover_server(void)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket");
        return "";
    }

    // allow broadcast
    int broadcast = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));

    struct sockaddr_in dest_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(PORT),
        .sin_addr.s_addr = inet_addr(BROADCAST_IP),
    };

    const char *msg = "Camera-c8:who_is_server";
    sendto(sock, msg, strlen(msg), 0, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    ESP_LOGI(TAG, "Sent discovery message");

    // wait for reponse
    char rx_buffer[128];
    struct sockaddr_in source_addr;
    socklen_t socklen = sizeof(source_addr);

    int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer) - 1, 0,
                       (struct sockaddr *)&source_addr, &socklen);
    if (len >= 0) {
        rx_buffer[len] = 0;
        ESP_LOGI(TAG, "Received: %s from %s", rx_buffer, inet_ntoa(source_addr.sin_addr));
    } else {
        ESP_LOGW(TAG, "No response or timeout");
    }
    char* ip = inet_ntoa(source_addr.sin_addr);
    close(sock);
    return ip;
}
