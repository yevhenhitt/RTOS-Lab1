
#include <stdio.h>
#include <stdint.h>
#include <windows.h>

#include "FreeRTOS.h"
#include "task.h"

#define ITERATIONS 100
#define EQUAL_PRIORITIES 0

typedef struct
{
    TickType_t planned;
    TickType_t start;
    TickType_t finish;
    TickType_t jitter;
} TaskLog;

typedef struct
{
    const char* name;
    uint32_t periodMs;
    uint32_t durationMs;
    UBaseType_t priority;

    uint64_t workIterations;
    TaskLog logs[ITERATIONS];
} TaskConfig;

#if EQUAL_PRIORITIES
#define PRIORITY_1 2
#define PRIORITY_2 2
#define PRIORITY_3 2
#else
#define PRIORITY_1 2
#define PRIORITY_2 3
#define PRIORITY_3 1
#endif

static TaskConfig tasks[] =
{
    { "GIYE_Task1", 18, 4, PRIORITY_1 },
    { "GIYE_Task2", 21, 4, PRIORITY_2 },
    { "GIYE_Task3", 39, 5, PRIORITY_3 }
};

static const TickType_t commonStart = 100;

static TaskHandle_t reportHandle = NULL;

/* Simulate computational workload. */
static void busyWork(uint64_t iterations)
{
    volatile uint32_t value = 1;

    for (uint64_t i = 0; i < iterations; i++)
    {
        value = value * 1664525u + 1013904223u;
    }
}

/* Estimate the number of iterations per millisecond. */
static uint64_t calibrateWork(void)
{
    LARGE_INTEGER frequency;
    LARGE_INTEGER start;
    LARGE_INTEGER finish;

    const uint64_t iterations = 10000000;

    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);

    busyWork(iterations);

    QueryPerformanceCounter(&finish);

    double elapsedMs =
        (double)(finish.QuadPart - start.QuadPart)
        * 1000.0 / frequency.QuadPart;

    return (uint64_t)(iterations / elapsedMs);
}

/* Periodic task implementation. */
static void periodicTask(void* parameters)
{
    TaskConfig* config = (TaskConfig*)parameters;

    TickType_t period =
        pdMS_TO_TICKS(config->periodMs);

    TickType_t lastWakeTime = 0;

    vTaskDelayUntil(&lastWakeTime, commonStart);

    for (int i = 0; i < ITERATIONS; i++)
    {
        TaskLog* log = &config->logs[i];

        log->planned = lastWakeTime;
        log->start = xTaskGetTickCount();

        log->jitter = log->start - log->planned;

        busyWork(config->workIterations);

        log->finish = xTaskGetTickCount();

        if (i < ITERATIONS - 1)
        {
            vTaskDelayUntil(&lastWakeTime, period);
        }
    }

    xTaskNotifyGive(reportHandle);

    vTaskSuspend(NULL);
}

/* Print measurements and jitter statistics. */
static void reportTask(void* parameters)
{
    (void)parameters;

    /* Wait until all three tasks have finished. */
    for (int i = 0; i < 3; i++)
    {
        ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
    }

    taskENTER_CRITICAL();

    printf("\n===== EXPERIMENT RESULTS =====\n");

    printf("Time Slicing: %d\n",
        configUSE_TIME_SLICING);

    printf("Equal priorities: %d\n",
        EQUAL_PRIORITIES);

    printf("Iterations per task: %d\n", ITERATIONS);

    for (int i = 0; i < 3; i++)
    {
        TaskConfig* config = &tasks[i];

        TickType_t minJitter = portMAX_DELAY;
        TickType_t maxJitter = 0;

        uint64_t totalJitter = 0;

        printf("\n%s | T=%u | C=%u | P=%u\n",
            config->name,
            (unsigned int)config->periodMs,
            (unsigned int)config->durationMs,
            (unsigned int)config->priority);

        printf("Planned | Start | Finish | Jitter\n");

        for (int j = 0; j < ITERATIONS; j++)
        {
            TaskLog* log = &config->logs[j];

            printf("%7lu | %5lu | %6lu | %6lu\n",
                (unsigned long)log->planned,
                (unsigned long)log->start,
                (unsigned long)log->finish,
                (unsigned long)log->jitter);

            if (log->jitter < minJitter)
                minJitter = log->jitter;

            if (log->jitter > maxJitter)
                maxJitter = log->jitter;

            totalJitter += log->jitter;
        }

        printf("Min jitter: %lu ticks\n",
            (unsigned long)minJitter);

        printf("Max jitter: %lu ticks\n",
            (unsigned long)maxJitter);

        printf("Avg jitter: %.2f ticks\n",
            (double)totalJitter / ITERATIONS);
    }

    printf("\n===== SUMMARY =====\n");

    printf("%-12s | %8s | %8s | %8s\n",
        "Task", "Min", "Max", "Average");

    for (int i = 0; i < 3; i++)
    {
        TickType_t min = portMAX_DELAY;
        TickType_t max = 0;
        uint64_t total = 0;

        for (int j = 0; j < ITERATIONS; j++)
        {
            TickType_t jitter = tasks[i].logs[j].jitter;

            if (jitter < min)
                min = jitter;

            if (jitter > max)
                max = jitter;

            total += jitter;
        }

        printf("%-12s | %8lu | %8lu | %8.2f\n",
            tasks[i].name,
            (unsigned long)min,
            (unsigned long)max,
            (double)total / ITERATIONS);
    }

    printf("\nExperiment completed.\n");

    taskEXIT_CRITICAL();

    vTaskSuspend(NULL);
}

void lab1_start(void)
{
    printf("RTOS Laboratory Work 1 | ID = 5\n");

    uint64_t iterationsPerMs = calibrateWork();

    printf("Calibration: %llu iterations/ms\n",
        (unsigned long long)iterationsPerMs);

    BaseType_t result = xTaskCreate(
        reportTask,
        "Report",
        configMINIMAL_STACK_SIZE * 8,
        NULL,
        tskIDLE_PRIORITY + 1,
        &reportHandle
    );

    configASSERT(result == pdPASS);

    for (int i = 0; i < 3; i++)
    {
        tasks[i].workIterations =
            iterationsPerMs * tasks[i].durationMs;

        result = xTaskCreate(
            periodicTask,
            tasks[i].name,
            configMINIMAL_STACK_SIZE * 4,
            &tasks[i],
            tasks[i].priority,
            NULL
        );

        configASSERT(result == pdPASS);
    }

    vTaskStartScheduler();
}
