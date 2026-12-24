//! `a{sv}` dictionaries, which the contract uses for every record.

use std::collections::HashMap;

use zbus::{OwnedVariant, Variant};

pub type Dict = HashMap<String, OwnedVariant>;

/// Converts plain data. Only a file descriptor can fail to convert, and the
/// contract has none.
pub fn value<'a>(value: impl Into<Variant<'a>>) -> OwnedVariant {
    let value: Variant<'a> = value.into();
    value
        .try_into_owned()
        .unwrap_or_else(|_| OwnedVariant::from(false))
}

/// Builds a [`Dict`]: `dict! { "name" => "eth0", "active" => true }`.
#[macro_export]
macro_rules! dict {
    ($($key:literal => $value:expr),* $(,)?) => {
        $crate::Dict::from([$(($key.to_owned(), $crate::dict::value($value))),*])
    };
}

#[cfg(test)]
mod tests {
    #[test]
    fn keeps_types() {
        let dict = dict! { "name" => "eth0", "active" => true, "strength" => 40u8 };
        assert_eq!(dict["name"].value_signature(), "s");
        assert_eq!(dict["active"].value_signature(), "b");
        assert_eq!(dict["strength"].value_signature(), "y");
    }
}
