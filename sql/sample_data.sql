INSERT OR IGNORE INTO patients(name,age,gender,phone,address) VALUES
 ('Ravi Kumar',34,'M','9000000001','Hyderabad'),
 ('Anita Sharma',28,'F','9000000002','Secunderabad'),
 ('Suresh Reddy',57,'M','9000000003','Warangal'),
 ('Priya Nair',41,'F','9000000004','Kochi'),
 ('Imran Khan',19,'M','9000000005','Hyderabad');

INSERT OR IGNORE INTO doctors(name,specialization,phone,fee) VALUES
 ('Dr. Meera Iyer','Cardiology','9111111101',800),
 ('Dr. Arjun Rao','Orthopedics','9111111102',600),
 ('Dr. Sana Ali','General Medicine','9111111103',400);

INSERT INTO appointments(patient_id,doctor_id,appt_date,appt_time,reason,status) VALUES
 (1,1,date('now','localtime'),'10:00','Chest pain','Scheduled'),
 (2,3,date('now','localtime'),'11:30','Fever','Scheduled'),
 (3,2,date('now','localtime','+1 day'),'09:30','Knee pain','Scheduled'),
 (4,1,date('now','localtime','-2 day'),'14:00','Routine checkup','Completed'),
 (5,3,date('now','localtime','-1 day'),'16:00','Cold','Cancelled');

INSERT INTO medical_records(patient_id,doctor_id,diagnosis,prescription,notes) VALUES
 (4,1,'Mild hypertension','Amlodipine 5mg','Review in 4 weeks'),
 (3,2,'Osteoarthritis (knee)','Physiotherapy, Paracetamol','Avoid stairs');
