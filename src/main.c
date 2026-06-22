#include "esp_log.h"
#include "esp_random.h" // <--- 关键：添加这一行以解决隐式声明错误
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdio.h>

#define END_OF_STREAM -1 // 定义结束标志

QueueHandle_t xQueue;
SemaphoreHandle_t xStartSemaphore; // Sender -> Print: 开始工作
SemaphoreHandle_t xDoneSemaphore;  // Print -> Sender: 完成工作

void vTaskPrint(void *pvParameters) {
  int received_value;
  while (1) {
    // 1. 等待开始信号
    if (xSemaphoreTake(xStartSemaphore, portMAX_DELAY) == pdTRUE) {
      ESP_LOGI("PRINT", "开始接收数据流...");

      // 2. 持续读取队列，直到收到结束标志
      while (xQueueReceive(xQueue, &received_value, portMAX_DELAY) == pdPASS) {
        if (received_value == END_OF_STREAM) {
          break; // 收到结束信号，退出循环
        }
        ESP_LOGI("PRINT", "处理数据: %d", received_value);
        vTaskDelay(pdMS_TO_TICKS(50)); // 模拟处理耗时
      }

      ESP_LOGI("PRINT", "所有数据处理完毕，通知发送方...");
      vTaskDelay(pdMS_TO_TICKS(20));
      // 3. 回复完成信号
      xSemaphoreGive(xDoneSemaphore);
    }
  }
}

void vTaskSender(void *pvParameters) {
  int data_count;
  int end_flag = END_OF_STREAM;

  while (1) {
    // 1. 动态决定数据量 (10-20)
    data_count = (esp_random() % 10) + 10;
    ESP_LOGI("SENDER", "本轮将发送 %d 个数据", data_count);

    // 2. 触发开始信号 (通知 Print 任务准备)
    xSemaphoreGive(xStartSemaphore);

    // 3. 发送数据流
    for (int i = 1; i <= data_count; i++) {
      // 注意：如果队列定义过小，这里会阻塞
      if (xQueueSend(xQueue, &i, pdMS_TO_TICKS(100)) != pdPASS) {
        ESP_LOGE("SENDER", "队列发送失败，可能溢出！");
      }
    }

    // 4. 关键：确保发送结束标志
    // 如果这里不发送，Print 任务将永远阻塞在 xQueueReceive
    if (xQueueSend(xQueue, &end_flag, pdMS_TO_TICKS(100)) == pdPASS) {
      ESP_LOGI("SENDER", "结束标志已入队");
    }

    // 5. 等待打印任务处理完成的反馈
    if (xSemaphoreTake(xDoneSemaphore, pdMS_TO_TICKS(5000)) == pdTRUE) {
      ESP_LOGI("SENDER", "收到打印完成确认，准备休眠...");

    } else {
      ESP_LOGE("SENDER", "等待确认超时！");
    }
    vTaskDelay(pdMS_TO_TICKS(20));
    // 6. 进入休眠
    esp_sleep_enable_timer_wakeup(30 * 1000000);
    esp_light_sleep_start();

    ESP_LOGI("SENDER", "唤醒，新的一轮开始");
  }
}

void app_main() {
  xQueue = xQueueCreate(20, sizeof(int));
  xStartSemaphore = xSemaphoreCreateBinary();
  xDoneSemaphore = xSemaphoreCreateBinary();

  xTaskCreate(vTaskPrint, "PrintTask", 3072, NULL, 5, NULL);
  xTaskCreate(vTaskSender, "SenderTask", 3072, NULL, 5, NULL);
}
