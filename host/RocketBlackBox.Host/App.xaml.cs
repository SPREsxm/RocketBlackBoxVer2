using System.Globalization;
using System.Windows;
using System.Windows.Data;

namespace RocketBlackBox.Host;

public partial class App : Application
{
}

/// <summary>Inverts a boolean value.</summary>
[ValueConversion(typeof(bool), typeof(bool))]
public class BoolNegateConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter,
        CultureInfo culture) =>
        value is bool b && !b;

    public object ConvertBack(object value, Type targetType, object parameter,
        CultureInfo culture) =>
        value is bool b && !b;
}
