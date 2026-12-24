//! The order in which requests arrived.

/// More senders than ever change the brightness at the same time.
const SENDERS: usize = 32;

/// Sender and serial number of a request.
pub type Request = (String, u32);

/// The newest request of each sender, in the order of their arrival.
///
/// A slider sends many requests at once and each runs in a task of its own.
/// The serial numbers sort those of one sender. Between senders, the first
/// step of the tasks counts.
#[derive(Debug, Default)]
pub struct Arrivals(Vec<Request>);

impl Arrivals {
    /// Notes a request. Call it once, before anything that can wait.
    pub fn note(&mut self, request: &Request) {
        if let Some(index) = self.0.iter().position(|(sender, _)| *sender == request.0) {
            if self.0[index].1 > request.1 {
                return;
            }
            self.0.remove(index);
        } else if self.0.len() >= SENDERS {
            self.0.remove(0);
        }
        self.0.push(request.clone());
    }

    /// Whether nothing arrived after this request, from any sender.
    pub fn is_newest(&self, request: &Request) -> bool {
        self.0.last() == Some(request)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn has_one_order_for_all_senders() {
        let request = |sender: &str, serial| (sender.to_owned(), serial);
        let mut arrivals = Arrivals::default();
        arrivals.note(&request(":1.1", 7));
        assert!(arrivals.is_newest(&request(":1.1", 7)));
        // Serial numbers of different senders say nothing.
        arrivals.note(&request(":1.2", 3));
        assert!(!arrivals.is_newest(&request(":1.1", 7)));
        assert!(arrivals.is_newest(&request(":1.2", 3)));
        // The task of an older request of the first sender starts late.
        arrivals.note(&request(":1.1", 6));
        assert!(!arrivals.is_newest(&request(":1.1", 6)));
        assert!(arrivals.is_newest(&request(":1.2", 3)));
        arrivals.note(&request(":1.1", 8));
        assert!(arrivals.is_newest(&request(":1.1", 8)));
        assert!(!arrivals.is_newest(&request(":1.2", 3)));
    }

    #[test]
    fn forgets_old_senders() {
        let mut arrivals = Arrivals::default();
        for number in 0..1000 {
            arrivals.note(&(format!(":1.{number}"), 1));
        }
        assert_eq!(arrivals.0.len(), SENDERS);
        assert!(arrivals.is_newest(&(":1.999".to_owned(), 1)));
    }
}
