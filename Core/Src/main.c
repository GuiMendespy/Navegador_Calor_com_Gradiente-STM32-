/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <math.h> // Biblioteca nativa para raiz quadrada (sqrtf)

/* Private variables ---------------------------------------------------------*/
SPI_HandleTypeDef hspi1;

/* USER CODE BEGIN PV */
int posX = 3;
int posY = 7;
float temperatura = 0.0;

// CONFIGURAÇÃO DOS INTERVALOS (Mude aqui quando alterar sua função matemática)
#define LIMITE_BAIXO    10.0f  // Abaixo disso: Verde
#define LIMITE_ALTO     35.0f  // Acima disso: Vermelho (Entre eles: Amarelo)

const uint8_t tabela_7seg[] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};
uint8_t digitos_display[4] = {0, 0, 0, 0};
/* USER CODE END PV */

/* Protótipos de Funções */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
void REG_USART1_Init(void);
void REG_USART1_Transmit(uint8_t *pData, uint16_t Size);
int REG_USART1_ReceiveNonBlocking(uint8_t *pData);
void REG_ADC2_Init(void);
uint32_t REG_ADC2_ReadChannel(uint8_t channel);

void MAX7219_SendCommand(uint8_t address, uint8_t data_matriz2, uint8_t data_matriz1);
void MAX7219_Init(void);
void Matriz_EscreverPonto(int x, int y);
void Display_MostrarTemperatura(float temp);
void Controlar_LEDs_Indicadores(float valor_analise);
void Delay_Fixo_MS(uint32_t ms);
void Delay_Fixo_US(uint32_t us);
void Processar_Joystick(void);

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_SPI1_Init();
  REG_USART1_Init();
  REG_ADC2_Init();
  MAX7219_Init();

  float temperatura_alvo = 0.0f;
  float temperatura_atual = 0.0f;
  float temperatura_anterior_print = -1.0f;
  uint32_t contador_gradiente = 0;
  uint8_t digito_atual = 0;

  Matriz_EscreverPonto(posX, posY);

  while (1)
  {
      // 1. MEIO DE LOCOMOÇÃO 1: SERIAL (AWSD)
      uint8_t rx_byte = 0;
      if (REG_USART1_ReceiveNonBlocking(&rx_byte)) {
          switch (rx_byte) {
              case 'w': case 'W': if (posX < 7) posX++; break;
              case 's': case 'S': if (posX > 0) posX--; break;
              case 'a': case 'A': if (posY > 0) posY--; break;
              case 'd': case 'D': if (posY < 15) posY++; break;
              default: break;
          }
          Matriz_EscreverPonto(posX, posY);
      }

      // 2. MEIO DE LOCOMOÇÃO 2: JOYSTICK
      Processar_Joystick();

      // 3. VARREDURA DO DISPLAY (Transistores)
      GPIOD->ODR &= ~(0xF00U);
      Delay_Fixo_US(10);
      uint32_t odr_limpo = GPIOD->ODR & 0xFFFFFF00;
      GPIOD->ODR = odr_limpo | digitos_display[digito_atual];
      GPIOD->ODR |= (1U << (8 + digito_atual));
      Delay_Fixo_MS(1);
      digito_atual = (digito_atual + 1) % 4;

      // 4. MOTOR DE CÁLCULO 3 (GRADIENTE E SUPERFÍCIE)
      contador_gradiente++;
      if (contador_gradiente >= 4) {
          contador_gradiente = 0;

          // Componentes do vetor posição em relação ao centro (Deslocamento)
          float dx = (float)posX - 3.5f;
          float dy = (float)posY - 7.5f;
          float k = 1.458f;

          // [APLICAÇÃO DE CÁLCULO 3]
          // 1. Campo Escalar (Função de Temperatura Z)
          temperatura_alvo = (dx * dx + dy * dy) * k;

          // 2. Derivadas Parciais Analíticas (Componentes do Vetor Gradiente)
          float df_dx = 2.0f * k * dx;
          float df_dy = 2.0f * k * dy;

          // 3. Magnitude do Vetor Gradiente ||Grad f||
          float magnitude_gradiente = sqrtf((df_dx * df_dx) + (df_dy * df_dy));

          // Filtro de Inércia Teórica para suavização do display
          if (temperatura_atual < temperatura_alvo) {
              temperatura_atual += 0.2f;
              if (temperatura_atual > temperatura_alvo) temperatura_atual = temperatura_alvo;
          }
          else if (temperatura_atual > temperatura_alvo) {
              temperatura_atual -= 0.2f;
              if (temperatura_atual < temperatura_alvo) temperatura_atual = temperatura_alvo;
          }

          // Atualiza o display de 7 segmentos com a Temperatura atual
          Display_MostrarTemperatura(temperatura_atual);

          // Atualiza os LEDs baseados no comportamento da função
          Controlar_LEDs_Indicadores(temperatura_atual);

          // Telemetria Serial
          if ((int)(temperatura_atual * 10) != (int)(temperatura_anterior_print * 10)) {
              uint8_t buffer[8];
              int valor_inteiro = (int)(temperatura_atual * 10.0f);
              if (valor_inteiro < 0) valor_inteiro = 0;
              buffer[0] = 'T'; buffer[1] = ':';
              buffer[2] = '0' + (valor_inteiro / 100);
              buffer[3] = '0' + ((valor_inteiro / 10) % 10);
              buffer[4] = '.';
              buffer[5] = '0' + (valor_inteiro % 10);
              buffer[6] = '\r'; buffer[7] = '\n';
              REG_USART1_Transmit(buffer, 8);
              temperatura_anterior_print = temperatura_atual;
          }
      }
  }
}

// ====================================================================
// CONTROLE DOS LEDS DE TEMPERATURA MEDIANTE INTERVALOS CONFIGURADOS
// ====================================================================
void Controlar_LEDs_Indicadores(float valor_analise) {
    // Apaga PC0, PC1 e PC2 limpos
    GPIOC->ODR &= ~(0x07U);

    if (valor_analise < LIMITE_BAIXO) {
        GPIOC->ODR |= GPIO_PIN_0;  // Acende VERDE (PC0)
    }
    else if (valor_analise >= LIMITE_BAIXO && valor_analise <= LIMITE_ALTO) {
        GPIOC->ODR |= GPIO_PIN_1;  // Acende AMARELO (PC1)
    }
    else {
        GPIOC->ODR |= GPIO_PIN_2;  // Acende VERMELHO (PC2)
    }
}

/* Inicialização complementar de GPIO para incluir as saídas dos LEDs */
static void MX_GPIO_Init(void) {
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE(); // Liga clock do pórtico C

  // Configuração dos Pinos PC0, PC1 e PC2 para os LEDs indicadores
  GPIO_InitStruct.Pin = GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_2;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  // Configurações antigas do PD0-PD11 e CS permanecem iguais...
  HAL_GPIO_WritePin(MAX7219_CS_GPIO_Port, MAX7219_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(GPIOD, 0xFFF, GPIO_PIN_RESET);
  GPIO_InitStruct.Pin = MAX7219_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(MAX7219_CS_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = 0xFFF; // PD0 a PD11
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);
}

/* Mantidas as demais funções acessórias idênticas (ADC, USART, MAX7219, Delays) */
void REG_ADC2_Init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_ADC2EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    GPIOA->MODER |= (3U << (0 * 2)) | (3U << (1 * 2));
    ADC2->CR2 |= ADC_CR2_ADON;
}
uint32_t REG_ADC2_ReadChannel(uint8_t channel) {
    ADC2->SQR3 = channel;
    ADC2->CR2 |= ADC_CR2_SWSTART;
    while (!(ADC2->SR & ADC_SR_EOC));
    return ADC2->DR;
}
void Processar_Joystick(void) {
    static uint32_t delay_debounce = 0;
    delay_debounce++;
    if (delay_debounce >= 60) {
        delay_debounce = 0;
        uint32_t adc_X = REG_ADC2_ReadChannel(0);
        uint32_t adc_Y = REG_ADC2_ReadChannel(1);
        int mudou = 0;
        if (adc_X < 1000) { if (posX > 0) { posX--; mudou = 1; } }
        else if (adc_X > 3000) { if (posX < 7) { posX++; mudou = 1; } }
        if (adc_Y < 1000) { if (posY > 0) { posY--; mudou = 1; } }
        else if (adc_Y > 3000) { if (posY < 15) { posY++; mudou = 1; } }
        if (mudou) Matriz_EscreverPonto(posX, posY);
    }
}
void Delay_Fixo_MS(uint32_t ms) { volatile uint32_t ciclos = ms * 16800; while(ciclos--) { __NOP(); } }
void Delay_Fixo_US(uint32_t us) { volatile uint32_t ciclos = us * 17; while(ciclos--) { __NOP(); } }
void REG_USART1_Init(void) {
  RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
  RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
  GPIOA->MODER &= ~((3U << (9 * 2)) | (3U << (10 * 2)));
  GPIOA->MODER |=  ((2U << (9 * 2)) | (2U << (10 * 2)));
  GPIOA->AFR[1] &= ~((0xFU << ((9 - 8) * 4)) | (0xFU << ((10 - 8) * 4)));
  GPIOA->AFR[1] |=  ((7U << ((9 - 8) * 4)) | (7U << ((10 - 8) * 4)));
  uint32_t apb2_clock = SystemCoreClock / 2;
  USART1->BRR = (apb2_clock / 115200);
  USART1->CR1 |= (USART_CR1_UE | USART_CR1_TE | USART_CR1_RE);
}
void REG_USART1_Transmit(uint8_t *pData, uint16_t Size) {
  for (uint16_t i = 0; i < Size; i++) { while (!(USART1->SR & USART_SR_TXE)); USART1->DR = pData[i]; }
  while (!(USART1->SR & USART_SR_TC));
}
int REG_USART1_ReceiveNonBlocking(uint8_t *pData) {
  if (USART1->SR & USART_SR_RXNE) { *pData = (uint8_t)(USART1->DR & 0xFF); return 1; }
  return 0;
}
void MAX7219_SendCommand(uint8_t address, uint8_t data_matriz2, uint8_t data_matriz1) {
    uint8_t buffer[4]; buffer[0] = address; buffer[1] = data_matriz2; buffer[2] = address; buffer[3] = data_matriz1;
    HAL_GPIO_WritePin(MAX7219_CS_GPIO_Port, MAX7219_CS_Pin, GPIO_PIN_RESET);
    HAL_SPI_Transmit(&hspi1, buffer, 4, HAL_MAX_DELAY);
    HAL_GPIO_WritePin(MAX7219_CS_GPIO_Port, MAX7219_CS_Pin, GPIO_PIN_SET);
}
void MAX7219_Init(void) {
    MAX7219_SendCommand(0x09, 0x00, 0x00); MAX7219_SendCommand(0x0A, 0x02, 0x02);
    MAX7219_SendCommand(0x0B, 0x07, 0x07); MAX7219_SendCommand(0x0C, 0x01, 0x01);
    MAX7219_SendCommand(0x0F, 0x00, 0x00); for (uint8_t i = 1; i <= 8; i++) MAX7219_SendCommand(i, 0x00, 0x00);
}
void Matriz_EscreverPonto(int x, int y) {
    for (uint8_t i = 1; i <= 8; i++) MAX7219_SendCommand(i, 0x00, 0x00);
    uint8_t linha_cmd = x + 1;
    if (y < 8) { MAX7219_SendCommand(linha_cmd, 0x00, (0x01 << y)); }
    else { MAX7219_SendCommand(linha_cmd, (0x01 << (y - 8)), 0x00); }
}
void Display_MostrarTemperatura(float temp) {
    if (temp < 0.0f) temp = 0.0f; if (temp > 99.9f) temp = 99.9f;
    int valor_inteiro = (int)(temp * 10.0f);
    digitos_display[0] = tabela_7seg[valor_inteiro / 100];
    digitos_display[1] = tabela_7seg[(valor_inteiro / 10) % 10] | 0x80;
    digitos_display[2] = tabela_7seg[valor_inteiro % 10];
    digitos_display[3] = 0x39;
}
void SystemClock_Config(void) {
  RCC_OscInitTypeDef RCC_OscInitStruct = {0}; RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  __HAL_RCC_PWR_CLK_ENABLE(); __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE; RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON; RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8; RCC_OscInitStruct.PLL.PLLN = 336; RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2; RCC_OscInitStruct.PLL.PLLQ = 7;
  HAL_RCC_OscConfig(&RCC_OscInitStruct);
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4; RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;
  HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5);
}
static void MX_SPI1_Init(void) {
  hspi1.Instance = SPI1; hspi1.Init.Mode = SPI_MODE_MASTER; hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT; hspi1.Init.CLKPolarity = SPI_POLARITY_LOW; hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT; hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16; hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  HAL_SPI_Init(&hspi1);
}
void Error_Handler(void) { while (1); }
