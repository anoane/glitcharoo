/* Passive acquisition on the original tester UART and pins. The V3 stimulus
 * command loop owns the UART; this module owns TIM2 only during ACQ. */
#include "acq_bridge.h"
#include "acquisition.h"
#include "bsp.h"

#define VREFINT_CAL (*(const uint16_t *)0x1fff75aau)
#define ACQ_LINE_CAPACITY 768u
#define ADC_WAIT_LIMIT 200000u
#define WATCHDOG_READY_TIMEOUT_CYCLES (HCLK_HZ / 20u)

/* CPU-only record storage belongs in CCM; TIM/ADC DMA never addresses it. */
__attribute__((section(".ccm"))) static struct acquisition current;
static char record_line[ACQ_LINE_CAPACITY];
static int terminal_pending;
static int watchdog_ready;
static uint32_t serial_errors_at_start;
static uint32_t transmit_bytes;
static uint32_t transmit_bytes_at_start;

struct line_writer
{
    char *data;
    unsigned length;
    unsigned capacity;
    int valid;
};

static void line_character(struct line_writer *writer, char c)
{
    if (writer->length + 1u >= writer->capacity)
    {
        writer->valid = 0;
        return;
    }
    writer->data[writer->length++] = c;
}

static void line_text(struct line_writer *writer, const char *value)
{
    while (*value != 0)
    {
        line_character(writer, *value++);
    }
}

static void line_number(struct line_writer *writer, uint32_t value)
{
    char reverse[10];
    unsigned length = 0u;
    do
    {
        reverse[length++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (length != 0u)
    {
        line_character(writer, reverse[--length]);
    }
}

static void line_field(struct line_writer *writer, const char *key, uint32_t value)
{
    line_character(writer, ' ');
    line_text(writer, key);
    line_character(writer, '=');
    line_number(writer, value);
}

static void line_word(struct line_writer *writer, const char *key, const char *value)
{
    line_character(writer, ' ');
    line_text(writer, key);
    line_character(writer, '=');
    line_text(writer, value);
}

static uint32_t acq_microseconds(void)
{
    return TIM2->CNT;
}

static void acq_timer_start(void)
{
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN;
    (void)RCC->APB1ENR1;
    TIM2->CR1 = 0u;
    TIM2->DIER = 0u;
    TIM2->SMCR = 0u;
    TIM2->CCER = 0u;
    TIM2->PSC = HCLK_HZ / 1000000u - 1u;
    TIM2->ARR = UINT32_MAX;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CNT = 0u;
    TIM2->CR1 = TIM_CR1_CEN;
}

static int adc_convert(ADC_TypeDef *adc, unsigned channel, uint16_t *value)
{
    uint32_t wait;
    if ((adc->CR & ADC_CR_ADEN) == 0u || (adc->CR & ADC_CR_ADSTART) != 0u)
    {
        return 0;
    }
    if (channel < 10u)
    {
        adc->SMPR1 = 7u << (channel * 3u);
    }
    else
    {
        adc->SMPR2 = 7u << ((channel - 10u) * 3u);
    }
    adc->SQR1 = channel << ADC_SQR1_SQ1_Pos;
    adc->ISR = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;
    adc->CR |= ADC_CR_ADSTART;
    for (wait = 0u; wait < ADC_WAIT_LIMIT; ++wait)
    {
        if ((adc->ISR & ADC_ISR_EOC) != 0u)
        {
            break;
        }
    }
    if (wait == ADC_WAIT_LIMIT || (adc->ISR & ADC_ISR_OVR) != 0u)
    {
        return 0;
    }
    *value = (uint16_t)adc->DR;
    return *value <= ACQ_ADC_MAX;
}

static int sample_channel(struct acquisition_record *record, unsigned channel, uint32_t frame,
                          uint32_t due)
{
    unsigned index;
    unsigned signal_channel;
    ADC_TypeDef *signal_adc;
    uint16_t discard;
    memset(record, 0, sizeof(*record));
    record->channel = channel;
    record->frame = frame;
    record->calibration = VREFINT_CAL;
    record->count = (uint16_t)current.config.samples;
    record->tick_us = acq_microseconds();
    record->late_us = record->tick_us - due;
    if (!adc_convert(ADC1, 18u, &discard))
    {
        return 0;
    }
    for (index = 0u; index < record->count; ++index)
    {
        if (!adc_convert(ADC1, 18u, &record->reference[index]))
        {
            return 0;
        }
    }
    signal_adc = channel == 1u ? ADC1 : ADC2;
    signal_channel = channel == 0u ? 4u : (channel == 1u ? 2u : 17u);
    if (!adc_convert(signal_adc, signal_channel, &discard))
    {
        return 0;
    }
    for (index = 0u; index < record->count; ++index)
    {
        if (!adc_convert(signal_adc, signal_channel, &record->raw[index]))
        {
            return 0;
        }
    }
    record->duration_us = acq_microseconds() - record->tick_us;
    return 1;
}

static void status_fields(struct line_writer *writer, int driving)
{
    uint32_t elapsed = acquisition_elapsed_us(&current, acq_microseconds());
    uint32_t bytes = transmit_bytes - transmit_bytes_at_start;
    line_word(writer, "state", acquisition_state_name(current.state));
    line_word(writer, "reason", acquisition_reason_name(current.reason));
    line_field(writer, "capture", current.generation);
    line_field(writer, "mask", current.config.mask);
    line_field(writer, "interval_ms", current.config.interval_ms);
    line_field(writer, "samples", current.config.samples);
    line_field(writer, "frames", current.frames_acquired);
    line_field(writer, "goal", current.plan.frames);
    line_field(writer, "duration_ms", current.plan.duration_ms);
    line_field(writer, "attempted", current.attempted);
    line_field(writer, "emitted", current.emitted);
    line_field(writer, "dropped", current.dropped);
    line_field(writer, "missed_frames", current.missed_frames);
    line_field(writer, "occupancy", current.occupancy);
    line_field(writer, "high_water", current.high_water);
    line_field(writer, "complete",
               acquisition_is_complete(&current) && cnt_rxerr == serial_errors_at_start);
    line_field(writer, "elapsed_us", elapsed);
    line_field(writer, "max_late_us", current.maximum_late_us);
    line_field(writer, "max_aperture_us", current.maximum_aperture_us);
    line_field(writer, "tx_pending", 0u);
    line_field(writer, "tx_bytes", bytes);
    line_field(writer, "records_per_s",
               elapsed == 0u ? 0u
                             : (uint32_t)udiv64((uint64_t)current.emitted * 1000000u, elapsed));
    line_field(writer, "bytes_per_s",
               elapsed == 0u ? 0u : (uint32_t)udiv64((uint64_t)bytes * 1000000u, elapsed));
    line_field(writer, "serial_errors", cnt_rxerr - serial_errors_at_start);
    line_field(writer, "total_serial_errors", cnt_rxerr);
    line_field(writer, "drive", driving ? 1u : 0u);
}

static int finish_line(struct line_writer *writer, int with_crc)
{
    unsigned index;
    uint32_t crc;
    static const char digits[] = "0123456789abcdef";
    if (!writer->valid)
    {
        return 0;
    }
    if (with_crc)
    {
        crc = acquisition_crc32(writer->data, writer->length);
        line_text(writer, " crc=");
        for (index = 0u; index < 8u; ++index)
        {
            line_character(writer, digits[(crc >> (28u - index * 4u)) & 15u]);
        }
    }
    line_character(writer, '\n');
    if (!writer->valid)
    {
        return 0;
    }
    writer->data[writer->length] = 0;
    put(writer->data);
    transmit_bytes += writer->length;
    return 1;
}

static void report_status(const struct b_source_state *source, int event)
{
    struct line_writer writer;
    writer.data = record_line;
    writer.length = 0u;
    writer.capacity = sizeof(record_line);
    writer.valid = 1;
    line_text(&writer, event ? "E" : "OK");
    status_fields(&writer, b_source_is_driving(source));
    if (!finish_line(&writer, event) && current.state == acq_running)
    {
        acquisition_stop(&current, acq_microseconds(), reason_serial);
    }
}

void b_acq_init(void)
{
    uint32_t started;
    acquisition_init(&current);
    IWDG->KR = 0xccccu;
    IWDG->KR = 0x5555u;
    IWDG->PR = 6u;
    IWDG->RLR = 4095u;
    /* IWDG register updates use the slow LSI clock. A CPU-loop count can
       expire before the update flags clear, especially with CCM code at -O2. */
    started = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - started) < WATCHDOG_READY_TIMEOUT_CYCLES)
    {
        if ((IWDG->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) == 0u)
        {
            watchdog_ready = 1;
            break;
        }
    }
    b_acq_feed();
}

void b_acq_feed(void)
{
    IWDG->KR = 0xaaaau;
}

int b_acq_busy(void)
{
    return b_acquisition_blocks_source(current.state == acq_running, terminal_pending);
}

void b_acq_status_suffix(const struct b_source_state *source)
{
    int passive = b_source_is_passive(source);
    kv("drive", b_source_is_driving(source));
    kv("passive", passive);
    kv("acq_busy", b_acq_busy());
    kvs("acq_state", acquisition_state_name(current.state));
    kvu("acq_capture", current.generation);
}

int b_acq_command(char **args, int count, const struct b_source_state *source)
{
    uint32_t value[3];
    unsigned index;
    int passive = b_source_is_passive(source);
    if (count == 1 && eq(args[0], "CAPS?"))
    {
        ok();
        kvs("channels", "LINE,OUT,SENSE");
        kv("drive", b_source_is_driving(source));
        kv("drive_capable", 1);
        kv("source_lease_supported", 1);
        kv("source_lease_ms_min", 100);
        kv("source_lease_ms_max", 30000);
        kv("dac_s_program", 1);
        kvs("dac_s_output_unit", "dac_code_12bit");
        kv("simultaneous", 0);
        kv("mask_min", 1);
        kv("mask_max", 7);
        kv("interval_ms_min", ACQ_MIN_INTERVAL_MS);
        kv("interval_ms_max", ACQ_MAX_INTERVAL_MS);
        kv("samples_min", 1);
        kv("samples_max", ACQ_MAX_SAMPLES);
        kv("duration_ms_max", ACQ_MAX_DURATION_MS);
        kv("ring_records", ACQ_RING_RECORDS);
        kv("adc_bits", 12);
        kv("timestamp_hz", 1000000);
        kv("timestamp_bits", 32);
        kv("wire_budget_bytes_s", ACQ_WIRE_BYTES_PER_SECOND);
        kv("line_bytes_max", ACQ_RECORD_LINE_CAPACITY);
        kv("input_mv_max", ACQ_MAX_INPUT_MV);
        kvs("digital", "inferred_analog_classifier");
        kvs("aperture", "software_sequential");
        kvs("overflow", "drop_new");
        kvs("timestamp", "batch_begin");
        kvs("dma", "none");
        kvs("firmware", "connected_b_v61");
        done();
        return 1;
    }
    if (count == 1 && eq(args[0], "HEALTH?"))
    {
        ok();
        kv("passive", passive);
        kv("drive", b_source_is_driving(source));
        kv("adc_ok", (ADC1->CR & ADC_CR_ADEN) != 0u && (ADC2->CR & ADC_CR_ADEN) != 0u);
        kv("watchdog_configured", watchdog_ready);
        kvu("up", millis());
        kvu("tick_us", acq_microseconds());
        kvu("serial_errors", cnt_rxerr);
        kvu("uart_brr", USART3->BRR);
        kvu("timer_psc", TIM2->PSC);
        kv("adc_clock_div", 4);
        kv("adc_sample_cycles_x2", 1281);
        kvu("clock_nominal_hz", HCLK_HZ);
        kvs("calibration", "factory_vref_only");
        done();
        return 1;
    }
    if (count < 2 || !eq(args[0], "ACQ"))
    {
        return 0;
    }
    if (count == 2 && eq(args[1], "STATUS?"))
    {
        report_status(source, 0);
        return 1;
    }
    if (count == 2 && eq(args[1], "STOP"))
    {
        acquisition_stop(&current, acq_microseconds(), reason_cancel);
        ok();
        kvs("command", "STOP");
        kvu("capture", current.generation);
        kvs("state", acquisition_state_name(current.state));
        done();
        return 1;
    }
    if (count == 5 && eq(args[1], "CONFIG"))
    {
        struct acquisition_config config = current.config;
        for (index = 0u; index < 3u; ++index)
        {
            if (!acquisition_parse_u32(args[index + 2u], &value[index]))
            {
                err("syntax");
                return 1;
            }
        }
        config.mask = value[0];
        config.interval_ms = value[1];
        config.samples = value[2];
        if (terminal_pending || !acquisition_configure(&current, &config))
        {
            err("config_state_range_or_wire_budget");
            return 1;
        }
        ok();
        kvs("command", "CONFIG");
        kvu("mask", config.mask);
        kvu("interval_ms", config.interval_ms);
        kvu("samples", config.samples);
        kvu("wire_bytes_frame", acquisition_wire_bytes(&config));
        done();
        return 1;
    }
    if (count == 3 && eq(args[1], "CHANNEL?"))
    {
        if (!acquisition_parse_u32(args[2], &value[0]) || value[0] >= ACQ_CHANNELS)
        {
            err("channel_range");
            return 1;
        }
        index = (unsigned)value[0];
        ok();
        kvs("command", "CHANNEL?");
        kvu("channel", index);
        kvu("low_mv", current.config.channel[index].low_mv);
        kvu("high_mv", current.config.channel[index].high_mv);
        kvu("samples", current.config.samples);
        kvu("enabled", (current.config.mask >> index) & 1u);
        kv("adc", index == 1u ? 1 : 2);
        kv("mux", index == 0u ? 4 : (index == 1u ? 2 : 17));
        done();
        return 1;
    }
    if (count == 5 && eq(args[1], "CHANNEL"))
    {
        struct acquisition_config config = current.config;
        for (index = 0u; index < 3u; ++index)
        {
            if (!acquisition_parse_u32(args[index + 2u], &value[index]))
            {
                err("syntax");
                return 1;
            }
        }
        if (value[0] >= ACQ_CHANNELS || value[1] >= value[2] || value[2] > ACQ_MAX_INPUT_MV)
        {
            err("channel_range");
            return 1;
        }
        config.channel[value[0]].low_mv = (uint16_t)value[1];
        config.channel[value[0]].high_mv = (uint16_t)value[2];
        if (terminal_pending || !acquisition_configure(&current, &config))
        {
            err("config_state");
            return 1;
        }
        ok();
        kvs("command", "CHANNEL");
        kvu("channel", value[0]);
        kvu("low_mv", value[1]);
        kvu("high_mv", value[2]);
        done();
        return 1;
    }
    if (count == 5 && eq(args[1], "START"))
    {
        struct acquisition_plan plan;
        if (eq(args[2], "finite"))
        {
            plan.mode = acq_finite;
        }
        else if (eq(args[2], "stream"))
        {
            plan.mode = acq_stream;
        }
        else
        {
            err("mode");
            return 1;
        }
        if (!acquisition_parse_u32(args[3], &plan.frames) ||
            !acquisition_parse_u32(args[4], &plan.duration_ms))
        {
            err("syntax");
            return 1;
        }
        if (terminal_pending || !watchdog_ready || !passive || (ADC1->CR & ADC_CR_ADEN) == 0u ||
            (ADC2->CR & ADC_CR_ADEN) == 0u || !acquisition_plan_valid(&current.config, &plan))
        {
            err("start_state_or_range");
            return 1;
        }
        acq_timer_start();
        if (!acquisition_start(&current, &plan, acq_microseconds()))
        {
            err("start_state_or_range");
            return 1;
        }
        serial_errors_at_start = cnt_rxerr;
        transmit_bytes_at_start = transmit_bytes;
        terminal_pending = 1;
        ok();
        kvs("command", "START");
        kvu("capture", current.generation);
        kvs("mode", args[2]);
        kvu("goal", plan.frames);
        kvu("duration_ms", plan.duration_ms);
        done();
        return 1;
    }
    err("unknown_or_range");
    return 1;
}

void b_acq_poll(const struct b_source_state *source)
{
    uint32_t frame, due;
    unsigned channel;
    const struct acquisition_record *record;
    if (current.state == acq_running)
    {
        if (!b_source_is_passive(source))
        {
            acquisition_stop(&current, acq_microseconds(), reason_passive);
        }
        else if (cnt_rxerr != serial_errors_at_start)
        {
            acquisition_stop(&current, acq_microseconds(), reason_serial);
        }
        else if (acquisition_due(&current, acq_microseconds(), &frame, &due))
        {
            for (channel = 0u; channel < ACQ_CHANNELS; ++channel)
            {
                if ((current.config.mask & (1u << channel)) != 0u)
                {
                    struct acquisition_record sample;
                    if (!sample_channel(&sample, channel, frame, due))
                    {
                        acquisition_stop(&current, acq_microseconds(), reason_adc);
                        break;
                    }
                    if (!acquisition_record_validate(&sample, &current.config))
                    {
                        acquisition_stop(&current, acq_microseconds(), reason_voltage);
                        break;
                    }
                    (void)acquisition_push(&current, &sample);
                }
            }
            acquisition_finish_frame(&current, acq_microseconds());
        }
    }
    record = acquisition_peek(&current);
    if (record != 0)
    {
        size_t length = acquisition_format_record(record, record_line, sizeof(record_line));
        if (length == 0u)
        {
            acquisition_stop(&current, acq_microseconds(), reason_serial);
            return;
        }
        put(record_line);
        transmit_bytes += (uint32_t)length;
        acquisition_pop(&current);
        return;
    }
    if (terminal_pending && current.state != acq_running)
    {
        report_status(source, 1);
        terminal_pending = 0;
    }
}
