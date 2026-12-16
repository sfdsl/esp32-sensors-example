#ifndef _BH1750_H_1
#define _BH1750_H_
#include <stdint.h>

#define I2C_MASTER_NUM              0                          /*!< I2C master i2c port number, the number of i2c peripheral interfaces available will depend on the chip */

/*bh1750 pin*/
#define I2C_MASTER_SCL_IO           5      /*!< GPIO number used for I2C master clock */
#define I2C_MASTER_SDA_IO           6      /*!< GPIO number used for I2C master data  */

#define I2C_MASTER_FREQ_HZ_SLOW     100000                     /*!< I2C master clock frequency */
#define I2C_MASTER_FREQ_HZ_FAST     400000                     /*!< I2C master clock frequency */
#define I2C_MASTER_TX_BUF_DISABLE   0                          /*!< I2C master doesn't need buffer */
#define I2C_MASTER_RX_BUF_DISABLE   0                          /*!< I2C master doesn't need buffer */
#define I2C_MASTER_TIMEOUT_MS       100

/* bh1750 addr*/
#define BH1750_SENSOR_ADDR_LOW      0x23        /*address pin low (GND) */
#define BH1750_SENSOR_ADDR_HIGH     0x24        /*address pin high (VCC) */
#define BH1750_SENSOR_ADDR BH1750_SENSOR_ADDR_LOW   /*ADDR PIN (GND)*/

#define BH1750_WHO_AM_I_REG_ADDR    0x75        /*!< Register addresses of the "who am I" register */

#define BH1750_PWR_MGMT_1_REG_ADDR         0x6B        /*!< Register addresses of the power managment register */
#define BH1750_RESET_BIT                   7

// bh1750 registers define
#define BH1750_POWER_DOWN   	   0x00	// power down
#define BH1750_POWER_ON			   0x01	// power on
#define BH1750_RESET			   0x07	// reset
#define BH1750_CON_H_RES_MODE	   0x10	// Continuously H-Resolution Mode
#define BH1750_CON_H_RES_MODE2	   0x11	// Continuously H-Resolution Mode2
#define BH1750_CON_L_RES_MODE	   0x13	// Continuously L-Resolution Mode
#define BH1750_ONE_H_RES_MODE	   0x20	// One Time H-Resolution Mode
#define BH1750_ONE_H_RES_MODE2	   0x21	// One Time H-Resolution Mode2
#define BH1750_ONE_L_RES_MODE	   0x23	// One Time L-Resolution Mode

#define I2C_SEND_DELAY 10



int i2c_master_init(void);
int bh1750_send(uint8_t data);
void bh1750_read_light(uint8_t *data);


#endif // _BH1750_H_