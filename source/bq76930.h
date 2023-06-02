#ifndef _BQ76930_H_
#define _BQ76930_H_

#define BQ76930_BATT_ADDR       0x08

#define BQ76930_SYS_STAT        0x00
#define BQ76930_CELLBAL1        0x01
#define BQ76930_CELLBAL2        0x02
#define BQ76930_SYS_CTRL1       0x04
#define BQ76930_SYS_CTRL2       0x05
#define BQ76930_PROTECT1        0x06
#define BQ76930_PROTECT2        0x07
#define BQ76930_PROTECT3        0x08
#define BQ76930_OV_TRIP         0x09
#define BQ76930_UV_TRIP         0x0A
#define BQ76930_CC_CFG          0x0B
#define BQ76930_VC1_HI          0x0C
#define BQ76930_VC1_LO          0x0D
#define BQ76930_VC2_HI          0x0E
#define BQ76930_VC2_LO          0x0F
#define BQ76930_VC3_HI          0x10
#define BQ76930_VC3_LO          0x11
#define BQ76930_VC4_HI          0x12
#define BQ76930_VC4_LO          0x13
#define BQ76930_VC5_HI          0x14
#define BQ76930_VC5_LO          0x15
#define BQ76930_VC6_HI          0x16
#define BQ76930_VC6_LO          0x17
#define BQ76930_VC7_HI          0x18
#define BQ76930_VC7_LO          0x19
#define BQ76930_BAT_HI          0x2A
#define BQ76930_BAT_LO          0x2B
#define BQ76930_TS1_HI          0x2C
#define BQ76930_TS1_LO          0x2D
#define BQ76930_TS2_HI          0x2E
#define BQ76930_TS2_LO          0x2F
#define BQ76930_CC_HI           0x32
#define BQ76930_CC_LO           0x33
#define BQ76930_ADCGAIN1        0x50
#define BQ76930_ADCOFFSET       0x51
#define BQ76930_ADCGAIN2        0x59

#define BQ76930_SYS_STAT_OCD            (1 << 0)
#define BQ76930_SYS_STAT_SCD            (1 << 1)
#define BQ76930_SYS_STAT_OV             (1 << 2)
#define BQ76930_SYS_STAT_UV             (1 << 3)
#define BQ76930_SYS_STAT_DEVICE_XREADY  (1 << 5)
#define BQ76930_SYS_STAT_CC_READY       (1 << 7)

#define BQ76930_SYS_STAT_MASK           0x3F

#define BQ76930_CELLBAL1_CB1            (1 << 0)
#define BQ76930_CELLBAL1_CB2            (1 << 1)
#define BQ76930_CELLBAL1_CB3            (1 << 2)
#define BQ76930_CELLBAL1_CB4            (1 << 3)
#define BQ76930_CELLBAL1_CB5            (1 << 4)

#define BQ76930_CELLBAL2_CB6            (1 << 0)
#define BQ76930_CELLBAL2_CB7            (1 << 1)
#define BQ76930_CELLBAL2_CB8            (1 << 2)
#define BQ76930_CELLBAL2_CB9            (1 << 3)
#define BQ76930_CELLBAL2_CB10           (1 << 4)

#define BQ76930_SYS_CTRL1_SHUT_B        (1 << 0)
#define BQ76930_SYS_CTRL1_SHUT_A        (1 << 1)
#define BQ76930_SYS_CTRL1_TEMP_SEL      (1 << 3)
#define BQ76930_SYS_CTRL1_ADC_EN        (1 << 4)

#define BQ76930_SYS_CTRL2_CHG_ON        (1 << 0)
#define BQ76930_SYS_CTRL2_DSG_ON        (1 << 1)
#define BQ76930_SYS_CTRL2_CC_EN         (1 << 6)

#define BQ76930_PROTECT1_SCD_T          (7 << 0)
#define BQ76930_PROTECT1_SCD_D          (3 << 3)
#define BQ76930_PROTECT1_RSNS           (1 << 7)

#define BQ76930_PROTECT2_OCD_T          (15 << 0)
#define BQ76930_PROTECT2_OCD_D          (7 << 4)

#define BQ76930_PROTECT3_OV_D           (3 << 4)
#define BQ76930_PROTECT3_UV_D           (3 << 6)

#define BQ76930_ADCGAIN1_ADCGAIN_HI     (3 << 2)
#define BQ76930_ADCGAIN2_ADCGAIN_LO     (7 << 5)

#define BQ76930_MICRO_DIV               1000000.0
#define BQ76930_MILLI_DIV               1000.0

#define BQ76930_CC_RESISTOR             (0.005)
#define BQ76930_CC_LSB                  (8.44)
#define BQ76930_CC_FORMAT(x)            ((double)((int16_t)(x) * BQ76930_CC_LSB / BQ76930_MICRO_DIV))
#define BQ76930_CURRENT_FORMAT(x)       ((double)(BQ76930_CC_FORMAT(x) / BQ76930_CC_RESISTOR))

#define BQ76930_CELL_NUM                6
#define BQ76930_VBAT_OFFSET(x)          ((double)(BQ76930_CELL_NUM * (int8_t)(x) / BQ76930_MILLI_DIV))
#define BQ76930_VBAT(x, gain, off)      ((double)(((4 * gain * x) / BQ76930_MICRO_DIV) + BQ76930_VBAT_OFFSET(off)))
#define BQ76930_VBAT_AVG(x, gain, off)  ((double)(BQ76930_VBAT(x, gain, off) / BQ76930_CELL_NUM))

#define BQ76930_VCELL(x, gain, off)     ((double)((gain * x / BQ76930_MICRO_DIV) + ((int8_t)(off) / BQ76930_MILLI_DIV)))

#define BQ76930_V_25                    1.200
#define BQ76930_V_TSX(x)                ((double)(x * 382 / BQ76930_MICRO_DIV))
#define BQ76930_DIE_TEMP(x)             ((double)(25.0 - ((BQ76930_V_TSX(x) - BQ76930_V_25) / 0.0042)))

typedef struct bq_struct {
    uint8_t sys_stat;
    uint8_t cellbal1;
    uint8_t cellbal2;
    uint8_t cellbal3;
    uint8_t sys_ctrl1;
    uint8_t sys_ctrl2;
    uint8_t protect1;
    uint8_t protect2;
    uint8_t protect3;
    uint8_t ov_trip;
    uint8_t uv_trip;
    uint8_t cc_cfg;
    uint16_t vc1;
    uint16_t vc2;
    uint16_t vc3;
    uint16_t vc4;
    uint16_t vc5;
    uint16_t vc6;
    uint16_t vc7;
    uint16_t vc8;
    uint16_t vc9;
    uint16_t vc10;
    uint16_t vc11;
    uint16_t vc12;
    uint16_t vc13;
    uint16_t vc14;
    uint16_t vc15;
    uint16_t bat;
    uint16_t ts1;
    uint16_t ts2;
    uint16_t ts3;
    uint16_t cc;
    uint16_t adc_gain;
    uint8_t adc_offset;
} __attribute__ ((packed)) bq_t;

inline uint16_t swap_uint16(uint16_t val)
{
    return ((val << 8) | (val >> 8));
}

#endif /* _BQ76930_H_ */
