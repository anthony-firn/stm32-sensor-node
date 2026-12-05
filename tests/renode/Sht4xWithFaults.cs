// SPDX-License-Identifier: Apache-2.0
//
// Test-only I2C target: Renode's own SHT45 model, unchanged, plus a switch
// that flips one bit of the temperature CRC byte in the next N frames read.
// The measurement encoding and CRCs come from Renode's model, not from this
// project, so the firmware's scaling and CRC code are checked against an
// independent implementation. Loaded at test time with `include @...cs`.
using Antmicro.Renode.Core;

namespace Antmicro.Renode.Peripherals.I2C
{
    public class Sht4xWithFaults : II2CPeripheral
    {
        public Sht4xWithFaults()
        {
            sensor = new SHT45();
        }

        public void Reset()
        {
            sensor.Reset();
            position = 0;
        }

        public void Write(byte[] data)
        {
            sensor.Write(data);
            position = 0; // a new command starts a new 6-byte frame
        }

        public byte[] Read(int count = 1)
        {
            var bytes = sensor.Read(count);
            for(var i = 0; i < bytes.Length; i++, position++)
            {
                if(position == TemperatureCrcIndex && CorruptFrames > 0)
                {
                    bytes[i] ^= 0x01;
                    CorruptFrames--;
                }
            }
            return bytes;
        }

        public void FinishTransmission()
        {
            sensor.FinishTransmission();
        }

        public decimal Temperature
        {
            get => sensor.Temperature;
            set => sensor.Temperature = value;
        }

        public double Humidity
        {
            get => sensor.Humidity;
            set => sensor.Humidity = value;
        }

        // Number of upcoming measurement frames whose temperature CRC is corrupted.
        public int CorruptFrames { get; set; }

        private const int TemperatureCrcIndex = 2;
        private readonly SHT45 sensor;
        private int position;
    }
}
